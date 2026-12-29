using System.Net;
using System.Net.Sockets;
using System.Net.WebSockets;
using System.Text;
using System.Text.Json;

public sealed record UdpMovementRelayOptions(int Port);

public sealed class UdpMovementRelay : BackgroundService
{
    private const int MaxDatagramBytes = 1200;
    private static readonly byte[] BindAck = Encoding.ASCII.GetBytes("DW3MPU1 ACK");
    private static readonly byte[] BindReady = Encoding.ASCII.GetBytes("DW3MPU1 READY");
    private readonly RaidRoomRegistry _rooms;
    private readonly UdpMovementRelayOptions _options;
    private readonly ILogger<UdpMovementRelay> _logger;

    public UdpMovementRelay(RaidRoomRegistry rooms, UdpMovementRelayOptions options, ILogger<UdpMovementRelay> logger)
    {
        _rooms = rooms;
        _options = options;
        _logger = logger;
    }

    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        using var udp = new UdpClient(new IPEndPoint(IPAddress.Any, _options.Port));
        _logger.LogInformation("Movement UDP relay listening on 0.0.0.0:{Port}", _options.Port);
        while (!stoppingToken.IsCancellationRequested)
        {
            UdpReceiveResult datagram;
            try { datagram = await udp.ReceiveAsync(stoppingToken); }
            catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested) { break; }
            if (TryReadHandshake(datagram.Buffer, out var command, out var role, out var token))
            {
                if (command == "BIND" && _rooms.CanBindUdp(token, role))
                    await udp.SendAsync(BindAck, datagram.RemoteEndPoint, stoppingToken);
                else if (command == "CONFIRM" && _rooms.TryBindUdp(token, role, datagram.RemoteEndPoint))
                    await udp.SendAsync(BindReady, datagram.RemoteEndPoint, stoppingToken);
                else if (command == "FALLBACK")
                    _rooms.TryUnbindUdp(token, role, datagram.RemoteEndPoint);
                continue;
            }
            if (datagram.Buffer.Length is 0 or > MaxDatagramBytes || !IsMovement(datagram.Buffer)) continue;
            if (!_rooms.TryRouteUdp(datagram.RemoteEndPoint, out var destination, out var tcpFallback)) continue;
            if (destination is not null)
                await udp.SendAsync(datagram.Buffer, destination, stoppingToken);
            else if (tcpFallback is not null)
            {
                try
                {
                    await tcpFallback.SendTextAsync(datagram.Buffer, stoppingToken);
                }
                catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested)
                {
                    break;
                }
                catch (OperationCanceledException ex)
                {
                    // A peer can close its HTTP response between the socket-state check
                    // in TryRouteUdp and this fallback send. Drop this movement frame;
                    // it must not terminate the hosted UDP listener.
                    _logger.LogDebug(ex, "Dropping TCP movement fallback for a disconnected peer");
                }
                catch (Exception ex) when (ex is WebSocketException or ObjectDisposedException)
                {
                    // Disconnect can race with SendAsync after Kestrel has completed
                    // the response stream. This is a lost movement frame, not a relay failure.
                    _logger.LogDebug(ex, "Dropping TCP movement fallback for a disconnected peer");
                }
            }
        }
    }

    private static bool TryReadHandshake(byte[] payload, out string command, out string role, out string token)
    {
        command = string.Empty;
        role = string.Empty;
        token = string.Empty;
        if (payload.Length is 0 or > 128) return false;
        var fields = Encoding.ASCII.GetString(payload).Split(' ', StringSplitOptions.RemoveEmptyEntries);
        if (fields.Length != 4 || fields[0] != "DW3MPU1" ||
            fields[1] is not ("BIND" or "CONFIRM" or "FALLBACK") ||
            fields[2] is not ("defender" or "raider") || fields[3].Length != 64) return false;
        foreach (var c in fields[3])
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return false;
        command = fields[1];
        role = fields[2];
        token = fields[3];
        return true;
    }

    private static bool IsMovement(byte[] payload)
    {
        try
        {
            using var document = JsonDocument.Parse(payload);
            var root = document.RootElement;
            if (root.ValueKind != JsonValueKind.Object || !root.TryGetProperty("type", out var type) ||
                type.ValueKind != JsonValueKind.String) return false;
            return type.GetString() is "raid.input" or "raid.pose" or "raid.target";
        }
        catch (JsonException) { return false; }
    }
}
