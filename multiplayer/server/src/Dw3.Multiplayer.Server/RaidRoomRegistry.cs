using System.Net.WebSockets;
using System.Security.Cryptography;
using System.Text;

public sealed class RaidRoomRegistry : BackgroundService
{
    public const int MaxRelayBytes = 8 * 1024;

    private const int MaxRooms = 2048;
    private const string RoomCodeAlphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    private static readonly TimeSpan RoomIdleTimeout = TimeSpan.FromMinutes(30);

    private readonly object _gate = new();
    private readonly Dictionary<string, Room> _rooms = new(StringComparer.Ordinal);

    public int ActiveRoomCount
    {
        get
        {
            lock (_gate)
            {
                RemoveExpiredRoomsLocked();
                return _rooms.Count;
            }
        }
    }

    public CreatedRoom? CreateRoom()
    {
        lock (_gate)
        {
            RemoveExpiredRoomsLocked();
            if (_rooms.Count >= MaxRooms)
            {
                return null;
            }

            string roomCode;
            do
            {
                roomCode = NewRoomCode();
            } while (_rooms.ContainsKey(roomCode));

            var token = NewToken();
            var room = new Room(roomCode, HashToken(token));
            _rooms.Add(roomCode, room);
            return new CreatedRoom(roomCode, token, room.LastActivityUtc.Add(RoomIdleTimeout));
        }
    }

    public string? ClaimRaiderToken(string roomCode)
    {
        lock (_gate)
        {
            if (!TryGetRoomLocked(roomCode, out var room) || room.RaiderTokenHash is not null)
            {
                return null;
            }

            var token = NewToken();
            room.RaiderTokenHash = HashToken(token);
            room.LastActivityUtc = DateTimeOffset.UtcNow;
            return token;
        }
    }

    public bool TryAttach(
        string roomCode,
        string token,
        RaidPeer peer,
        out string peerRole,
        out RaidPeer? otherPeer)
    {
        peerRole = string.Empty;
        otherPeer = null;
        var tokenHash = HashToken(token);

        lock (_gate)
        {
            if (!TryGetRoomLocked(roomCode, out var room))
            {
                return false;
            }

            RaidPeer? current;
            if (CryptographicOperations.FixedTimeEquals(tokenHash, room.DefenderTokenHash))
            {
                peerRole = "defender";
                current = room.Defender;
                if (current is { Socket.State: WebSocketState.Open })
                {
                    return false;
                }

                peer.Role = peerRole;
                room.Defender = peer;
                otherPeer = room.Raider;
            }
            else if (room.RaiderTokenHash is not null &&
                     CryptographicOperations.FixedTimeEquals(tokenHash, room.RaiderTokenHash))
            {
                peerRole = "raider";
                current = room.Raider;
                if (current is { Socket.State: WebSocketState.Open })
                {
                    return false;
                }

                peer.Role = peerRole;
                room.Raider = peer;
                otherPeer = room.Defender;
            }
            else
            {
                return false;
            }

            room.LastActivityUtc = DateTimeOffset.UtcNow;
            return true;
        }
    }

    public RaidPeer? GetOtherPeer(string roomCode, RaidPeer peer)
    {
        lock (_gate)
        {
            if (!TryGetRoomLocked(roomCode, out var room))
            {
                return null;
            }

            room.LastActivityUtc = DateTimeOffset.UtcNow;
            var other = peer.Role == "defender" ? room.Raider : room.Defender;
            return other is { Socket.State: WebSocketState.Open } ? other : null;
        }
    }

    public RaidPeer? Detach(string roomCode, RaidPeer peer)
    {
        lock (_gate)
        {
            if (!TryGetRoomLocked(roomCode, out var room))
            {
                return null;
            }

            if (peer.Role == "defender" && ReferenceEquals(room.Defender, peer))
            {
                room.Defender = null;
                room.LastActivityUtc = DateTimeOffset.UtcNow;
                return room.Raider is { Socket.State: WebSocketState.Open } ? room.Raider : null;
            }

            if (peer.Role == "raider" && ReferenceEquals(room.Raider, peer))
            {
                room.Raider = null;
                room.LastActivityUtc = DateTimeOffset.UtcNow;
                return room.Defender is { Socket.State: WebSocketState.Open } ? room.Defender : null;
            }

            return null;
        }
    }

    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        using var timer = new PeriodicTimer(TimeSpan.FromMinutes(1));
        while (await timer.WaitForNextTickAsync(stoppingToken))
        {
            lock (_gate)
            {
                RemoveExpiredRoomsLocked();
            }
        }
    }

    private bool TryGetRoomLocked(string roomCode, out Room room)
    {
        var normalized = roomCode.ToUpperInvariant();
        if (_rooms.TryGetValue(normalized, out room!) &&
            DateTimeOffset.UtcNow - room.LastActivityUtc <= RoomIdleTimeout)
        {
            return true;
        }

        if (room is not null)
        {
            _rooms.Remove(normalized);
            room.Defender?.Socket.Abort();
            room.Raider?.Socket.Abort();
        }

        room = null!;
        return false;
    }

    private void RemoveExpiredRoomsLocked()
    {
        var cutoff = DateTimeOffset.UtcNow - RoomIdleTimeout;
        var expired = _rooms.Values.Where(room => room.LastActivityUtc < cutoff).ToArray();
        foreach (var room in expired)
        {
            _rooms.Remove(room.Code);
            room.Defender?.Socket.Abort();
            room.Raider?.Socket.Abort();
        }
    }

    private static string NewRoomCode()
    {
        var bytes = RandomNumberGenerator.GetBytes(8);
        return string.Concat(bytes.Select(value => RoomCodeAlphabet[value & 31]));
    }

    private static string NewToken() =>
        Convert.ToBase64String(RandomNumberGenerator.GetBytes(32))
            .TrimEnd('=')
            .Replace('+', '-')
            .Replace('/', '_');

    private static byte[] HashToken(string token) =>
        SHA256.HashData(Encoding.UTF8.GetBytes(token));

    public sealed record CreatedRoom(string RoomCode, string Token, DateTimeOffset ExpiresAtUtc);

    private sealed class Room
    {
        public Room(string code, byte[] defenderTokenHash)
        {
            Code = code;
            DefenderTokenHash = defenderTokenHash;
            LastActivityUtc = DateTimeOffset.UtcNow;
        }

        public string Code { get; }
        public byte[] DefenderTokenHash { get; }
        public byte[]? RaiderTokenHash { get; set; }
        public RaidPeer? Defender { get; set; }
        public RaidPeer? Raider { get; set; }
        public DateTimeOffset LastActivityUtc { get; set; }
    }
}

public sealed class RaidPeer
{
    private readonly SemaphoreSlim _sendGate = new(1, 1);

    public RaidPeer(WebSocket socket)
    {
        Socket = socket;
    }

    public WebSocket Socket { get; }
    public string Role { get; set; } = string.Empty;

    public Task SendJsonAsync(object message, CancellationToken cancellationToken) =>
        SendTextAsync(System.Text.Json.JsonSerializer.SerializeToUtf8Bytes(message), cancellationToken);

    public async Task SendTextAsync(byte[] payload, CancellationToken cancellationToken)
    {
        await _sendGate.WaitAsync(cancellationToken);
        try
        {
            if (Socket.State == WebSocketState.Open)
            {
                await Socket.SendAsync(new ArraySegment<byte>(payload), WebSocketMessageType.Text, true, cancellationToken);
            }
        }
        finally
        {
            _sendGate.Release();
        }
    }
}
