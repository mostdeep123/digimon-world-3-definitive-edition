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
builder.Services.AddRateLimiter(options =>
{
    options.RejectionStatusCode = StatusCodes.Status429TooManyRequests;
    options.AddPolicy("match-connect", context => RateLimitPartition.GetFixedWindowLimiter(
        GetRateLimitKey(context), _ => new FixedWindowRateLimiterOptions
        {
            PermitLimit = 30,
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
    activeMatches = rooms.ActiveMatchCount,
    waitingDefenders = rooms.WaitingDefenderCount,
    waitingRaiders = rooms.WaitingRaiderCount
}));

app.MapGet("/ws/raid", HandleRaidWebSocketAsync).RequireRateLimiting("match-connect");

app.Run();

static string GetRateLimitKey(HttpContext context) =>
    context.Connection.RemoteIpAddress?.ToString() ?? "unknown";

static async Task HandleRaidWebSocketAsync(HttpContext context, RaidRoomRegistry matches)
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
        if (authPayload is null || !TryReadAuth(authPayload, out var role))
        {
            await RejectAsync(socket, "auth_required", context.RequestAborted);
            return;
        }

        peer = new RaidPeer(socket);
        if (!matches.TryJoinQueue(role, peer, out var otherPeer))
        {
            await RejectAsync(socket, "matchmaking_unavailable", context.RequestAborted);
            return;
        }

        await peer.SendJsonAsync(new { type = "auth.ok", protocolVersion = 1, role }, context.RequestAborted);
        if (otherPeer is not null)
        {
            await peer.SendJsonAsync(new { type = "match.ready", peerRole = otherPeer.Role }, context.RequestAborted);
            await otherPeer.SendJsonAsync(new { type = "match.ready", peerRole = peer.Role }, context.RequestAborted);
        }
        else
        {
            await peer.SendJsonAsync(new { type = "match.waiting" }, context.RequestAborted);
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

            var target = matches.GetOtherPeer(peer);
            if (target is null)
            {
                await peer.SendJsonAsync(new { type = "match.waiting" }, context.RequestAborted);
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
            var otherPeer = matches.Detach(peer);
            if (otherPeer is not null && otherPeer.Socket.State == WebSocketState.Open)
            {
                try
                {
                    await otherPeer.SendJsonAsync(new { type = "match.peer_disconnected" }, CancellationToken.None);
                    if (peer.Role == "defender" && otherPeer.Socket.State == WebSocketState.Open)
                    {
                        await otherPeer.Socket.CloseOutputAsync(WebSocketCloseStatus.NormalClosure,
                            "peer disconnected; rejoin matchmaking to reconnect", CancellationToken.None);
                    }
                    else if (peer.Role == "raider" && otherPeer.Socket.State == WebSocketState.Open)
                    {
                        var nextRaider = matches.RequeueDefender(otherPeer);
                        if (nextRaider is not null)
                        {
                            await otherPeer.SendJsonAsync(new { type = "match.ready", peerRole = "raider" }, CancellationToken.None);
                            await nextRaider.SendJsonAsync(new { type = "match.ready", peerRole = "defender" }, CancellationToken.None);
                        }
                    }
                }
                catch (Exception ex) when (ex is WebSocketException or OperationCanceledException)
                {
                    // The other peer may have closed at the same time.
                }
            }
        }
    }
}

static bool TryReadAuth(byte[] payload, out string role)
{
    role = string.Empty;
    try
    {
        using var document = JsonDocument.Parse(payload);
        var root = document.RootElement;
        if (root.ValueKind != JsonValueKind.Object ||
            !root.TryGetProperty("type", out var type) || type.GetString() != "auth" ||
            !root.TryGetProperty("protocolVersion", out var version) || version.GetInt32() != 1 ||
            !root.TryGetProperty("role", out var roleValue) || roleValue.ValueKind != JsonValueKind.String)
        {
            return false;
        }

        role = roleValue.GetString() ?? string.Empty;
        return role is "defender" or "raider";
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
