using System.Net;
using System.Net.WebSockets;
using System.Text.Json;
using System.Threading.RateLimiting;

var builder = WebApplication.CreateBuilder(args);

builder.WebHost.ConfigureKestrel(options =>
{
    options.Limits.MaxRequestBodySize = 1024;
    options.Limits.MaxConcurrentConnections = 256;
});

builder.Services.AddSingleton<RaidRoomRegistry>();
builder.Services.AddHostedService(services => services.GetRequiredService<RaidRoomRegistry>());
builder.Services.AddRateLimiter(options =>
{
    options.RejectionStatusCode = StatusCodes.Status429TooManyRequests;
    options.AddPolicy("room-create", context => RateLimitPartition.GetFixedWindowLimiter(
        GetRateLimitKey(context), _ => new FixedWindowRateLimiterOptions
        {
            PermitLimit = 6,
            Window = TimeSpan.FromMinutes(1),
            QueueLimit = 0,
            AutoReplenishment = true
        }));
    options.AddPolicy("room-join", context => RateLimitPartition.GetFixedWindowLimiter(
        GetRateLimitKey(context), _ => new FixedWindowRateLimiterOptions
        {
            PermitLimit = 12,
            Window = TimeSpan.FromMinutes(1),
            QueueLimit = 0,
            AutoReplenishment = true
        }));
});

var app = builder.Build();
app.UseRouting();
app.UseRateLimiter();
app.UseWebSockets(new WebSocketOptions { KeepAliveInterval = TimeSpan.FromSeconds(20) });

app.MapGet("/healthz", (RaidRoomRegistry rooms) => Results.Ok(new
{
    status = "ok",
    protocolVersion = 1,
    activeRooms = rooms.ActiveRoomCount
}));

app.MapPost("/api/v1/rooms", (RaidRoomRegistry rooms) =>
{
    var room = rooms.CreateRoom();
    return room is null
        ? Results.StatusCode(StatusCodes.Status503ServiceUnavailable)
        : Results.Ok(new
        {
            protocolVersion = 1,
            roomCode = room.RoomCode,
            defenderToken = room.Token,
            expiresAtUtc = room.ExpiresAtUtc
        });
}).RequireRateLimiting("room-create");

app.MapPost("/api/v1/rooms/{roomCode}/join", (string roomCode, RaidRoomRegistry rooms) =>
{
    var token = rooms.ClaimRaiderToken(roomCode);
    return token is null
        ? Results.NotFound(new { error = "room_unavailable" })
        : Results.Ok(new { protocolVersion = 1, roomCode = roomCode.ToUpperInvariant(), raiderToken = token });
}).RequireRateLimiting("room-join");

app.MapGet("/ws/raid/{roomCode}", HandleRaidWebSocketAsync);

app.Run();

static string GetRateLimitKey(HttpContext context) =>
    context.Connection.RemoteIpAddress?.ToString() ?? "unknown";

static async Task HandleRaidWebSocketAsync(HttpContext context, string roomCode, RaidRoomRegistry rooms)
{
    if (!context.WebSockets.IsWebSocketRequest)
    {
        context.Response.StatusCode = StatusCodes.Status400BadRequest;
        await context.Response.WriteAsJsonAsync(new { error = "websocket_required" }, context.RequestAborted);
        return;
    }

    using var socket = await context.WebSockets.AcceptWebSocketAsync();
    RaidPeer? peer = null;

    try
    {
        var authPayload = await ReceiveTextFrameAsync(socket, 2048, context.RequestAborted);
        if (authPayload is null || !TryReadAuth(authPayload, out var token))
        {
            await RejectAsync(socket, "auth_required", context.RequestAborted);
            return;
        }

        peer = new RaidPeer(socket);
        if (!rooms.TryAttach(roomCode, token, peer, out var peerRole, out var otherPeer))
        {
            await RejectAsync(socket, "room_or_token_invalid", context.RequestAborted);
            return;
        }

        await peer.SendJsonAsync(new { type = "auth.ok", protocolVersion = 1, role = peerRole }, context.RequestAborted);
        if (otherPeer is not null)
        {
            await peer.SendJsonAsync(new { type = "room.ready", peerRole = otherPeer.Role }, context.RequestAborted);
            await otherPeer.SendJsonAsync(new { type = "room.ready", peerRole = peer.Role }, context.RequestAborted);
        }

        while (socket.State == WebSocketState.Open && !context.RequestAborted.IsCancellationRequested)
        {
            var payload = await ReceiveTextFrameAsync(socket, RaidRoomRegistry.MaxRelayBytes, context.RequestAborted);
            if (payload is null)
            {
                break;
            }

            if (!IsRaidMessage(payload))
            {
                await RejectAsync(socket, "raid_message_required", context.RequestAborted);
                break;
            }

            var target = rooms.GetOtherPeer(roomCode, peer);
            if (target is null)
            {
                await peer.SendJsonAsync(new { type = "room.waiting" }, context.RequestAborted);
                continue;
            }

            await target.SendTextAsync(payload, context.RequestAborted);
        }
    }
    catch (OperationCanceledException) when (context.RequestAborted.IsCancellationRequested)
    {
        // The HTTP connection was closed by the client or host.
    }
    catch (WebSocketException)
    {
        // A dropped mobile or desktop connection ends this peer session.
    }
    catch (InvalidDataException)
    {
        if (socket.State == WebSocketState.Open)
        {
            await socket.CloseAsync(WebSocketCloseStatus.InvalidMessageType, "invalid frame", CancellationToken.None);
        }
    }
    finally
    {
        if (peer is not null)
        {
            var otherPeer = rooms.Detach(roomCode, peer);
            if (otherPeer is not null && otherPeer.Socket.State == WebSocketState.Open)
            {
                try
                {
                    await otherPeer.SendJsonAsync(new { type = "room.peer_disconnected" }, CancellationToken.None);
                }
                catch (WebSocketException)
                {
                    // The other peer may have closed at the same time.
                }
            }
        }
    }
}

static bool TryReadAuth(byte[] payload, out string token)
{
    token = string.Empty;
    try
    {
        using var document = JsonDocument.Parse(payload);
        var root = document.RootElement;
        if (root.ValueKind != JsonValueKind.Object ||
            !root.TryGetProperty("type", out var type) || type.GetString() != "auth" ||
            !root.TryGetProperty("protocolVersion", out var version) || version.GetInt32() != 1 ||
            !root.TryGetProperty("token", out var tokenValue) || tokenValue.ValueKind != JsonValueKind.String)
        {
            return false;
        }

        token = tokenValue.GetString() ?? string.Empty;
        return token.Length is >= 32 and <= 64;
    }
    catch (JsonException)
    {
        return false;
    }
    catch (InvalidOperationException)
    {
        return false;
    }
    catch (FormatException)
    {
        return false;
    }
}

static bool IsRaidMessage(byte[] payload)
{
    try
    {
        using var document = JsonDocument.Parse(payload);
        var root = document.RootElement;
        return root.ValueKind == JsonValueKind.Object &&
               root.TryGetProperty("type", out var type) &&
               type.ValueKind == JsonValueKind.String &&
               type.GetString()!.StartsWith("raid.", StringComparison.Ordinal);
    }
    catch (JsonException)
    {
        return false;
    }
}

static async Task<byte[]?> ReceiveTextFrameAsync(WebSocket socket, int maxBytes, CancellationToken cancellationToken)
{
    using var stream = new MemoryStream();
    var buffer = new byte[2048];

    while (true)
    {
        var result = await socket.ReceiveAsync(new ArraySegment<byte>(buffer), cancellationToken);
        if (result.MessageType == WebSocketMessageType.Close)
        {
            return null;
        }

        if (result.MessageType != WebSocketMessageType.Text || stream.Length + result.Count > maxBytes)
        {
            throw new InvalidDataException("Unsupported or oversized WebSocket frame.");
        }

        stream.Write(buffer, 0, result.Count);
        if (result.EndOfMessage)
        {
            return stream.ToArray();
        }
    }
}

static Task RejectAsync(WebSocket socket, string code, CancellationToken cancellationToken) =>
    socket.State == WebSocketState.Open
        ? CloseWithErrorAsync(socket, code, cancellationToken)
        : Task.CompletedTask;

static async Task CloseWithErrorAsync(WebSocket socket, string code, CancellationToken cancellationToken)
{
    await socket.SendAsync(
        new ArraySegment<byte>(JsonSerializer.SerializeToUtf8Bytes(new { type = "error", code })),
        WebSocketMessageType.Text,
        true,
        cancellationToken);
    await socket.CloseAsync(WebSocketCloseStatus.PolicyViolation, code, cancellationToken);
}
