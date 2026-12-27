using System.Net.WebSockets;

public sealed class RaidRoomRegistry
{
    public const int MaxRelayBytes = 8 * 1024;
    private const int MaxQueuedPeersPerRole = 512;
    private readonly object _gate = new();
    private readonly Queue<RaidPeer> _defenders = new();
    private readonly Queue<RaidPeer> _raiders = new();
    private readonly Dictionary<RaidPeer, RaidPeer> _matches = new();

    public int ActiveMatchCount
    {
        get { lock (_gate) return _matches.Count / 2; }
    }

    public int WaitingDefenderCount
    {
        get { lock (_gate) return _defenders.Count; }
    }

    public int WaitingRaiderCount
    {
        get { lock (_gate) return _raiders.Count; }
    }

    public bool TryJoinQueue(string role, RaidPeer peer, out RaidPeer? otherPeer)
    {
        otherPeer = null;
        if (role is not ("defender" or "raider")) return false;
        lock (_gate)
        {
            var ownQueue = role == "defender" ? _defenders : _raiders;
            var oppositeQueue = role == "defender" ? _raiders : _defenders;
            if (ownQueue.Count >= MaxQueuedPeersPerRole) return false;

            peer.Role = role;
            while (oppositeQueue.TryDequeue(out var candidate))
            {
                if (candidate.Socket.State != WebSocketState.Open) continue;
                _matches[peer] = candidate;
                _matches[candidate] = peer;
                otherPeer = candidate;
                return true;
            }

            ownQueue.Enqueue(peer);
            return true;
        }
    }

    public RaidPeer? GetOtherPeer(RaidPeer peer)
    {
        lock (_gate)
        {
            return _matches.TryGetValue(peer, out var other) && other.Socket.State == WebSocketState.Open
                ? other : null;
        }
    }

    public RaidPeer? Detach(RaidPeer peer)
    {
        lock (_gate)
        {
            RemoveFromQueue(_defenders, peer);
            RemoveFromQueue(_raiders, peer);
            if (!_matches.Remove(peer, out var other)) return null;
            _matches.Remove(other);
            return other.Socket.State == WebSocketState.Open ? other : null;
        }
    }

    public RaidPeer? RequeueDefender(RaidPeer defender)
    {
        lock (_gate)
        {
            if (defender.Role != "defender" || defender.Socket.State != WebSocketState.Open ||
                _matches.ContainsKey(defender)) return null;
            while (_raiders.TryDequeue(out var raider))
            {
                if (raider.Socket.State != WebSocketState.Open) continue;
                _matches[defender] = raider;
                _matches[raider] = defender;
                return raider;
            }
            _defenders.Enqueue(defender);
            return null;
        }
    }

    private static void RemoveFromQueue(Queue<RaidPeer> queue, RaidPeer peer)
    {
        if (queue.Count == 0) return;
        var count = queue.Count;
        for (var i = 0; i < count; i++)
        {
            var queued = queue.Dequeue();
            if (!ReferenceEquals(queued, peer)) queue.Enqueue(queued);
        }
    }
}

public sealed class RaidPeer
{
    private readonly SemaphoreSlim _sendGate = new(1, 1);

    public RaidPeer(WebSocket socket) { Socket = socket; }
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
                await Socket.SendAsync(new ArraySegment<byte>(payload), WebSocketMessageType.Text, true, cancellationToken);
        }
        finally { _sendGate.Release(); }
    }
}
