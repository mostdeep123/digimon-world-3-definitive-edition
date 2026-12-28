using System.Net;
using System.Net.WebSockets;
using System.Security.Cryptography;

public sealed class RaidRoomRegistry
{
    public const int MaxRelayBytes = 8 * 1024;
    private const int MaxQueuedPeersPerRole = 512;
    private readonly object _gate = new();
    private readonly Dictionary<int, Queue<RaidPeer>> _defenders = new()
    {
        [1] = new Queue<RaidPeer>(),
        [2] = new Queue<RaidPeer>()
    };
    private readonly Dictionary<int, Queue<RaidPeer>> _raiders = new()
    {
        [1] = new Queue<RaidPeer>(),
        [2] = new Queue<RaidPeer>()
    };
    private readonly Dictionary<RaidPeer, RaidPeer> _matches = new();
    private readonly Dictionary<string, RaidPeer> _resumeTokens = new(StringComparer.Ordinal);
    private readonly Dictionary<RaidPeer, IPEndPoint> _udpEndpoints = new();
    private readonly Dictionary<RaidPeer, DateTime> _udpLastSeenUtc = new();
    private readonly Dictionary<IPEndPoint, RaidPeer> _udpPeers = new();

    public int ActiveMatchCount
    {
        get { lock (_gate) return _matches.Count / 2; }
    }

    public int WaitingDefenderCount
    {
        get { lock (_gate) return _defenders.Values.Sum(queue => queue.Count); }
    }

    public int WaitingRaiderCount
    {
        get { lock (_gate) return _raiders.Values.Sum(queue => queue.Count); }
    }

    public bool TryJoinQueue(string role, int protocolVersion, RaidPeer peer, out RaidPeer? otherPeer)
    {
        otherPeer = null;
        if (role is not ("defender" or "raider") || protocolVersion is not (1 or 2)) return false;
        lock (_gate)
        {
            var ownQueues = role == "defender" ? _defenders : _raiders;
            var oppositeQueues = role == "defender" ? _raiders : _defenders;
            var ownQueue = ownQueues[protocolVersion];
            var oppositeQueue = oppositeQueues[protocolVersion];
            if (ownQueue.Count >= MaxQueuedPeersPerRole) return false;

            peer.Role = role;
            peer.ProtocolVersion = protocolVersion;
            while (oppositeQueue.TryDequeue(out var candidate))
            {
                if (candidate.Socket.State != WebSocketState.Open) continue;
                AssignResumeTokens(peer, candidate);
                _matches[peer] = candidate;
                _matches[candidate] = peer;
                otherPeer = candidate;
                return true;
            }

            ownQueue.Enqueue(peer);
            return true;
        }
    }

    public bool TryResume(string role, int protocolVersion, string token, RaidPeer peer, out RaidPeer? otherPeer)
    {
        otherPeer = null;
        if (role is not ("defender" or "raider") || protocolVersion != 2 || string.IsNullOrEmpty(token)) return false;
        lock (_gate)
        {
            if (!_resumeTokens.TryGetValue(token, out var disconnected) || disconnected.Role != role ||
                disconnected.ProtocolVersion != protocolVersion || disconnected.BattleActive == false ||
                disconnected.ResumeUntilUtc is not DateTime until) return false;
            if (until <= DateTime.UtcNow)
            {
                ExpireSuspendedMatchLocked(disconnected);
                return false;
            }
            if (disconnected.Socket.State == WebSocketState.Open || !_matches.TryGetValue(disconnected, out var oldOther))
                return false;

            _resumeTokens.Remove(token);
            _matches.Remove(disconnected);
            if (oldOther is not null) _matches.Remove(oldOther);
            peer.Role = role;
            peer.ProtocolVersion = protocolVersion;
            peer.BattleActive = true;
            peer.ResumeToken = token;
            peer.ResumeUntilUtc = null;
            _resumeTokens[token] = peer;
            _matches[peer] = oldOther!;
            if (oldOther is not null) _matches[oldOther] = peer;
            otherPeer = oldOther is not null && oldOther.Socket.State == WebSocketState.Open ? oldOther : null;
            return true;
        }
    }

    public bool CanBindUdp(string token, string role)
    {
        lock (_gate)
        {
            return _resumeTokens.TryGetValue(token, out var peer) && peer.Role == role && peer.ProtocolVersion == 2 &&
                peer.ResumeUntilUtc is null && _matches.ContainsKey(peer) && peer.Socket.State == WebSocketState.Open;
        }
    }

    public bool TryBindUdp(string token, string role, IPEndPoint endpoint)
    {
        lock (_gate)
        {
            if (!_resumeTokens.TryGetValue(token, out var peer) || peer.Role != role || peer.ProtocolVersion != 2 ||
                peer.ResumeUntilUtc is not null || !_matches.ContainsKey(peer) || peer.Socket.State != WebSocketState.Open)
                return false;
            RemoveUdpEndpointLocked(peer);
            var bound = new IPEndPoint(endpoint.Address, endpoint.Port);
            _udpEndpoints[peer] = bound;
            _udpLastSeenUtc[peer] = DateTime.UtcNow;
            _udpPeers[bound] = peer;
            return true;
        }
    }

    public bool TryRouteUdp(IPEndPoint source, out IPEndPoint? destination, out RaidPeer? tcpFallback)
    {
        destination = null;
        tcpFallback = null;
        lock (_gate)
        {
            if (!_udpPeers.TryGetValue(source, out var peer) || !_matches.TryGetValue(peer, out var other)) return false;
            if (other.ResumeUntilUtc is DateTime until)
            {
                if (until <= DateTime.UtcNow) ExpireSuspendedMatchLocked(other);
                return false;
            }
            if (_udpEndpoints.TryGetValue(other, out var otherEndpoint) &&
                _udpLastSeenUtc.TryGetValue(other, out var lastSeen) &&
                DateTime.UtcNow - lastSeen <= TimeSpan.FromSeconds(4))
            {
                destination = new IPEndPoint(otherEndpoint.Address, otherEndpoint.Port);
                return true;
            }
            RemoveUdpEndpointLocked(other);
            if (other.Socket.State == WebSocketState.Open)
            {
                tcpFallback = other;
                return true;
            }
            return false;
        }
    }

    public void TryUnbindUdp(string token, string role, IPEndPoint endpoint)
    {
        lock (_gate)
        {
            if (!_resumeTokens.TryGetValue(token, out var peer) || peer.Role != role ||
                !_udpEndpoints.TryGetValue(peer, out var current) || !current.Equals(endpoint)) return;
            RemoveUdpEndpointLocked(peer);
        }
    }

    private void RemoveUdpEndpointLocked(RaidPeer peer)
    {
        if (_udpEndpoints.Remove(peer, out var endpoint)) _udpPeers.Remove(endpoint);
        _udpLastSeenUtc.Remove(peer);
    }

    public RaidPeer? GetOtherPeer(RaidPeer peer)
    {
        lock (_gate)
        {
            if (!_matches.TryGetValue(peer, out var other)) return null;
            if (other.ResumeUntilUtc is DateTime until && until <= DateTime.UtcNow)
            {
                ExpireSuspendedMatchLocked(other);
                return null;
            }
            return other.Socket.State == WebSocketState.Open ? other : null;
        }
    }

    public bool HasBattleSuspendedPeer(RaidPeer peer)
    {
        lock (_gate)
        {
            if (!_matches.TryGetValue(peer, out var other) || other.ResumeUntilUtc is not DateTime until) return false;
            if (until > DateTime.UtcNow) return true;
            ExpireSuspendedMatchLocked(other);
            return false;
        }
    }

    public void ObserveBattleMessage(RaidPeer peer, byte[] payload)
    {
        string? type;
        try
        {
            using var document = System.Text.Json.JsonDocument.Parse(payload);
            var root = document.RootElement;
            if (root.ValueKind != System.Text.Json.JsonValueKind.Object ||
                !root.TryGetProperty("type", out var typeValue) || typeValue.ValueKind != System.Text.Json.JsonValueKind.String)
                return;
            type = typeValue.GetString();
        }
        catch (System.Text.Json.JsonException)
        {
            return;
        }

        if (peer.ProtocolVersion != 2 || type is null) return;
        lock (_gate)
        {
            if (!_matches.TryGetValue(peer, out var other)) return;
            if (type is "raid.battle.turn" or "raid.battle.command" or "raid.battle.commit")
            {
                peer.BattleActive = true;
                other.BattleActive = true;
            }
            else if (type is "raid.battle.result" or "raid.battle.abort")
            {
                peer.BattleActive = false;
                other.BattleActive = false;
                RemoveResumeToken(peer);
                RemoveResumeToken(other);
            }
        }
    }

    public (RaidPeer? OtherPeer, bool BattleSuspended) Disconnect(RaidPeer peer)
    {
        lock (_gate)
        {
            RemoveUdpEndpointLocked(peer);
            foreach (var queue in _defenders.Values) RemoveFromQueue(queue, peer);
            foreach (var queue in _raiders.Values) RemoveFromQueue(queue, peer);
            if (!_matches.TryGetValue(peer, out var other)) return (null, false);
            if (peer.ProtocolVersion == 2 && peer.BattleActive && !string.IsNullOrEmpty(peer.ResumeToken))
            {
                peer.ResumeUntilUtc = DateTime.UtcNow.AddSeconds(60);
                _resumeTokens[peer.ResumeToken] = peer;
                return (other.Socket.State == WebSocketState.Open ? other : null, true);
            }
            RemoveMatchLocked(peer, other);
            return (other.Socket.State == WebSocketState.Open ? other : null, false);
        }
    }

    public RaidPeer? RequeueDefender(RaidPeer defender)
    {
        lock (_gate)
        {
            if (defender.Role != "defender" || defender.Socket.State != WebSocketState.Open ||
                _matches.ContainsKey(defender)) return null;
            if (defender.ProtocolVersion is not (1 or 2)) return null;
            var raiderQueue = _raiders[defender.ProtocolVersion];
            while (raiderQueue.TryDequeue(out var raider))
            {
                if (raider.Socket.State != WebSocketState.Open) continue;
                AssignResumeTokens(defender, raider);
                _matches[defender] = raider;
                _matches[raider] = defender;
                return raider;
            }
            _defenders[defender.ProtocolVersion].Enqueue(defender);
            return null;
        }
    }

    private void AssignResumeTokens(RaidPeer first, RaidPeer second)
    {
        RemoveUdpEndpointLocked(first);
        RemoveUdpEndpointLocked(second);
        RemoveResumeToken(first);
        RemoveResumeToken(second);
        first.BattleActive = second.BattleActive = false;
        first.ResumeUntilUtc = second.ResumeUntilUtc = null;
        if (first.ProtocolVersion != 2 || second.ProtocolVersion != 2) return;
        first.ResumeToken = NewResumeToken();
        second.ResumeToken = NewResumeToken();
        _resumeTokens[first.ResumeToken] = first;
        _resumeTokens[second.ResumeToken] = second;
    }

    private static string NewResumeToken() => Convert.ToHexString(RandomNumberGenerator.GetBytes(32));

    private void RemoveResumeToken(RaidPeer peer)
    {
        RemoveUdpEndpointLocked(peer);
        if (!string.IsNullOrEmpty(peer.ResumeToken)) _resumeTokens.Remove(peer.ResumeToken);
        peer.ResumeToken = string.Empty;
        peer.ResumeUntilUtc = null;
    }

    private void RemoveMatchLocked(RaidPeer first, RaidPeer second)
    {
        _matches.Remove(first);
        _matches.Remove(second);
        RemoveResumeToken(first);
        RemoveResumeToken(second);
        first.BattleActive = second.BattleActive = false;
    }

    private void ExpireSuspendedMatchLocked(RaidPeer disconnected)
    {
        if (!_matches.TryGetValue(disconnected, out var other)) return;
        RemoveMatchLocked(disconnected, other);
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
    public int ProtocolVersion { get; set; } = 1;
    public string ResumeToken { get; set; } = string.Empty;
    public DateTime? ResumeUntilUtc { get; set; }
    public bool BattleActive { get; set; }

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
