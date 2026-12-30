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

var udpPort = int.TryParse(Environment.GetEnvironmentVariable("DW3_MP_UDP_PORT"), out var configuredUdpPort)
    ? configuredUdpPort : 7444;
if (udpPort < 1 || udpPort > 65535) throw new InvalidOperationException("DW3_MP_UDP_PORT must be 1..65535.");

builder.Services.AddSingleton<RaidRoomRegistry>();
builder.Services.AddSingleton(new UdpMovementRelayOptions(udpPort));
builder.Services.AddHostedService<UdpMovementRelay>();
builder.Services.AddHostedService<BattleTurnTimerService>();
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
app.UseWebSockets(new WebSocketOptions
{
    // The shipped Windows .107 receiver waits for text frames while movement uses UDP.
    // Send a small application frame below to wake that receiver; control-frame pings
    // aren't surfaced to the game's text-frame parser. Don't require a pong from it.
    KeepAliveInterval = TimeSpan.Zero
});

app.MapGet("/healthz", (RaidRoomRegistry rooms) => Results.Ok(new
{
    status = "ok",
    protocolVersion = 2,
    activeMatches = rooms.ActiveMatchCount,
    waitingDefenders = rooms.WaitingDefenderCount,
    waitingRaiders = rooms.WaitingRaiderCount,
    battleTurnTimeoutSeconds = RaidRoomRegistry.BattleTurnTimeoutSeconds,
    udpPort
}));

app.MapGet("/ws/raid", (HttpContext context, RaidRoomRegistry matches, ILoggerFactory loggerFactory) =>
    HandleRaidWebSocketAsync(context, matches, udpPort, loggerFactory.CreateLogger("RaidWebSocket")))
    .RequireRateLimiting("match-connect");

app.Run();

static string GetRateLimitKey(HttpContext context) =>
    context.Connection.RemoteIpAddress?.ToString() ?? "unknown";

static async Task HandleRaidWebSocketAsync(HttpContext context, RaidRoomRegistry matches, int udpPort, ILogger logger)
{
    if (!context.WebSockets.IsWebSocketRequest)
    {
        context.Response.StatusCode = StatusCodes.Status400BadRequest;
        await context.Response.WriteAsJsonAsync(new { error = "websocket_required" }, context.RequestAborted);
        return;
    }

    using var socket = await context.WebSockets.AcceptWebSocketAsync();
    RaidPeer? peer = null;
    CancellationTokenSource? heartbeatStop = null;
    Task? heartbeatTask = null;

    try
    {
        var authPayload = await ReceiveTextFrameAsync(socket, 2048, context.RequestAborted);
        if (authPayload is null || !TryReadAuth(authPayload, out var role, out var protocolVersion, out var resumeToken))
        {
            await RejectAsync(socket, "auth_required", context.RequestAborted);
            return;
        }

        peer = new RaidPeer(socket);
        var resumed = !string.IsNullOrEmpty(resumeToken);
        RaidPeer? otherPeer;
        if (resumed)
        {
            if (!matches.TryResume(role, protocolVersion, resumeToken!, peer, out otherPeer))
            {
                await RejectAsync(socket, "resume_unavailable", context.RequestAborted);
                return;
            }
        }
        else if (!matches.TryJoinQueue(role, protocolVersion, peer, out otherPeer))
        {
            await RejectAsync(socket, "matchmaking_unavailable", context.RequestAborted);
            return;
        }

        await peer.SendJsonAsync(new { type = "auth.ok", protocolVersion, role }, context.RequestAborted);
        if (resumed)
        {
            await peer.SendJsonAsync(new { type = "match.resumed", peerRole = otherPeer?.Role ?? (role == "defender" ? "raider" : "defender"), udpPort }, context.RequestAborted);
            if (otherPeer is not null)
                await otherPeer.SendJsonAsync(new { type = "match.resumed", peerRole = role, udpPort }, context.RequestAborted);
        }
        else if (otherPeer is not null)
        {
            await peer.SendJsonAsync(new { type = "match.ready", peerRole = otherPeer.Role, resumeToken = peer.ResumeToken, udpPort }, context.RequestAborted);
            await otherPeer.SendJsonAsync(new { type = "match.ready", peerRole = peer.Role, resumeToken = otherPeer.ResumeToken, udpPort }, context.RequestAborted);
        }
        else
        {
            await peer.SendJsonAsync(new { type = "match.waiting" }, context.RequestAborted);
        }

        heartbeatStop = CancellationTokenSource.CreateLinkedTokenSource(context.RequestAborted);
        heartbeatTask = SendApplicationHeartbeatsAsync(peer, heartbeatStop.Token, heartbeatStop, logger);

        while (socket.State == WebSocketState.Open && !heartbeatStop.IsCancellationRequested)
        {
            byte[]? payload;
            using (var receiveTimeout = CancellationTokenSource.CreateLinkedTokenSource(heartbeatStop.Token))
            {
                receiveTimeout.CancelAfter(TimeSpan.FromSeconds(12));
                try
                {
                    payload = await ReceiveTextFrameAsync(socket, RaidRoomRegistry.MaxRelayBytes, receiveTimeout.Token);
                }
                catch (OperationCanceledException) when (!heartbeatStop.IsCancellationRequested &&
                                                         receiveTimeout.IsCancellationRequested)
                {
                    logger.LogInformation(
                        "Client heartbeat timed out: role={Role}, timeoutSeconds=12, connectionId={ConnectionId}",
                        peer.Role, context.Connection.Id);
                    break;
                }
            }
            if (payload is null)
            {
                break;
            }

            if (IsClientHeartbeat(payload)) continue;

            if (!IsRaidMessage(payload))
            {
                await RejectAsync(socket, "raid_message_required", context.RequestAborted);
                break;
            }

            if (!matches.ObserveBattleMessage(peer, payload)) continue;
            var isBattleSetupMessage = TryReadBattleSetupSummary(payload, out var battleType,
                out var battleId, out var battleSequence);
            var target = matches.GetOtherPeer(peer);
            if (target is null)
            {
                if (isBattleSetupMessage)
                    logger.LogWarning(
                        "Cannot relay battle setup message: type={Type}, battleId={BattleId}, sequence={Sequence}, fromRole={Role}, battleActive={BattleActive}, connectionId={ConnectionId}",
                        battleType, battleId, battleSequence, peer.Role, peer.BattleActive, context.Connection.Id);
                if (!matches.HasBattleSuspendedPeer(peer))
                    await peer.SendJsonAsync(new { type = "match.waiting" }, context.RequestAborted);
                continue;
            }

            await target.SendTextAsync(payload, context.RequestAborted);
            if (isBattleSetupMessage)
                logger.LogInformation(
                    "Relayed battle setup message: type={Type}, battleId={BattleId}, sequence={Sequence}, fromRole={Role}, toRole={TargetRole}, connectionId={ConnectionId}",
                    battleType, battleId, battleSequence, peer.Role, target.Role, context.Connection.Id);
        }
    }
    catch (OperationCanceledException) when (context.RequestAborted.IsCancellationRequested ||
                                             heartbeatStop?.IsCancellationRequested == true)
    {
        // The HTTP connection was closed by the client or host.
    }
    catch (WebSocketException ex)
    {
        logger.LogInformation(ex,
            "Raid WebSocket transport ended: role={Role}, state={SocketState}, connectionId={ConnectionId}",
            peer?.Role ?? "unauthenticated", socket.State, context.Connection.Id);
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
        heartbeatStop?.Cancel();
        if (heartbeatTask is not null) await heartbeatTask;
        heartbeatStop?.Dispose();

        if (peer is not null)
        {
            logger.LogInformation(
                "Raid WebSocket ended: role={Role}, protocolVersion={ProtocolVersion}, battleActive={BattleActive}, requestAborted={RequestAborted}, connectionId={ConnectionId}",
                peer.Role, peer.ProtocolVersion, peer.BattleActive, context.RequestAborted.IsCancellationRequested, context.Connection.Id);
            var disconnect = matches.Disconnect(peer);
            var otherPeer = disconnect.OtherPeer;
            if (disconnect.BattleSuspended)
            {
                logger.LogInformation(
                    "Keeping match suspended for reconnect grace: disconnectedRole={DisconnectedRole}, remainingRole={RemainingRole}, graceSeconds=60, connectionId={ConnectionId}",
                    peer.Role, otherPeer?.Role ?? "none", context.Connection.Id);
                if (otherPeer is not null && otherPeer.Socket.State == WebSocketState.Open)
                {
                    try
                    {
                        await otherPeer.SendJsonAsync(new { type = "match.peer_disconnected", graceSeconds = 60 }, CancellationToken.None);
                    }
                    catch (Exception ex) when (ex is WebSocketException or OperationCanceledException)
                    {
                        // The remaining peer may have closed at the same time.
                    }
                }
            }
            else if (otherPeer is not null && otherPeer.Socket.State == WebSocketState.Open)
            {
                try
                {
                    logger.LogInformation(
                        "Closing remaining field peer after disconnect: disconnectedRole={DisconnectedRole}, remainingRole={RemainingRole}, connectionId={ConnectionId}",
                        peer.Role, otherPeer.Role, context.Connection.Id);
                    // Shipped clients leave matchmaking when a field peer is lost and reconnect
                    // on a new WebSocket. Do not requeue this old Defender socket: the client is
                    // already closing it, and a duplicate peer-disconnected frame causes a second
                    // stop/retry cycle. Battle disconnects keep their separate 60-second path above.
                    await otherPeer.Socket.CloseOutputAsync(WebSocketCloseStatus.NormalClosure,
                        "peer disconnected; rejoin matchmaking", CancellationToken.None);
                }
                catch (Exception ex) when (ex is WebSocketException or OperationCanceledException or ObjectDisposedException)
                {
                    // The other peer may have closed at the same time.
                }
            }
        }
    }
}

static async Task SendApplicationHeartbeatsAsync(RaidPeer peer, CancellationToken cancellationToken,
                                                  CancellationTokenSource connectionStop, ILogger logger)
{
    using var timer = new PeriodicTimer(TimeSpan.FromSeconds(3));
    try
    {
        while (await timer.WaitForNextTickAsync(cancellationToken))
        {
            await peer.SendJsonAsync(new { type = "server.heartbeat" }, cancellationToken);
        }
    }
    catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
    {
        // The peer handler ended; stop sending frames before its WebSocket is disposed.
    }
    catch (Exception ex)
    {
        logger.LogInformation(ex, "Server heartbeat failed for role={Role}; ending peer session", peer.Role);
        connectionStop.Cancel();
    }
}

static bool TryReadAuth(byte[] payload, out string role, out int protocolVersion, out string? resumeToken)
{
    role = string.Empty;
    protocolVersion = 0;
    resumeToken = null;
    try
    {
        using var document = JsonDocument.Parse(payload);
        var root = document.RootElement;
        if (root.ValueKind != JsonValueKind.Object ||
            !root.TryGetProperty("type", out var type) || type.GetString() != "auth" ||
            !root.TryGetProperty("protocolVersion", out var version) || !version.TryGetInt32(out protocolVersion) ||
            (protocolVersion != 1 && protocolVersion != 2) ||
            !root.TryGetProperty("role", out var roleValue) || roleValue.ValueKind != JsonValueKind.String)
        {
            return false;
        }

        role = roleValue.GetString() ?? string.Empty;
        if (root.TryGetProperty("resumeToken", out var tokenValue))
        {
            if (tokenValue.ValueKind != JsonValueKind.String) return false;
            resumeToken = tokenValue.GetString();
            if (resumeToken is null || resumeToken.Length != 64 || !resumeToken.All(Uri.IsHexDigit)) return false;
        }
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

static bool IsClientHeartbeat(byte[] payload)
{
    try
    {
        using var document = JsonDocument.Parse(payload);
        var root = document.RootElement;
        return root.ValueKind == JsonValueKind.Object &&
               root.TryGetProperty("type", out var type) &&
               type.ValueKind == JsonValueKind.String &&
               type.GetString() is "client.heartbeat" or "raid.heartbeat";
    }
    catch (JsonException)
    {
        return false;
    }
}

static bool TryReadBattleSetupSummary(byte[] payload, out string type, out uint battleId, out uint sequence)
{
    type = string.Empty;
    battleId = 0;
    sequence = 0;
    try
    {
        using var document = JsonDocument.Parse(payload);
        var root = document.RootElement;
        if (root.ValueKind != JsonValueKind.Object ||
            !root.TryGetProperty("type", out var typeValue) || typeValue.ValueKind != JsonValueKind.String)
            return false;
        var messageType = typeValue.GetString();
        if (messageType is not ("raid.battle.offer" or "raid.battle.roster" or "raid.battle.ready")) return false;
        if (!root.TryGetProperty("battleId", out var battleIdValue) || !battleIdValue.TryGetUInt32(out battleId) ||
            !root.TryGetProperty("sequence", out var sequenceValue) || !sequenceValue.TryGetUInt32(out sequence))
            return false;
        type = messageType;
        return true;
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
