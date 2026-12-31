using System.Net;
using System.Net.WebSockets;
using System.Security.Cryptography;

public sealed class RaidRoomRegistry
{
    public const int MaxRelayBytes = 8 * 1024;
    public const int BattleTurnTimeoutSeconds = 30;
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
    private readonly Dictionary<RaidPeer, BattleTurnTimer> _battleTurnTimers = new();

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
            if (oldOther is not null)
            {
                _matches[oldOther] = peer;
                if (_battleTurnTimers.Remove(disconnected, out var timer))
                {
                    timer.ReplacePeer(disconnected, peer);
                    _battleTurnTimers[peer] = timer;
                    _battleTurnTimers[oldOther!] = timer;
                }
                else if (_battleTurnTimers.TryGetValue(oldOther, out timer))
                    _battleTurnTimers[peer] = timer;
                if (_battleTurnTimers.TryGetValue(peer, out timer)) ResumeTurnTimer(timer, DateTime.UtcNow);
            }
            otherPeer = oldOther is not null && oldOther.Socket.State == WebSocketState.Open ? oldOther : null;
            return true;
        }
    }

    public bool CanBindUdp(string token, string role)
    {
        lock (_gate)
        {
            if (!_resumeTokens.TryGetValue(token, out var peer) || peer.Role != role || peer.ProtocolVersion != 2 ||
                peer.ResumeUntilUtc is not null || !_matches.TryGetValue(peer, out var other) ||
                peer.Socket.State != WebSocketState.Open) return false;
            return other.ResumeUntilUtc is null;
        }
    }

    public bool TryBindUdp(string token, string role, IPEndPoint endpoint)
    {
        lock (_gate)
        {
            if (!_resumeTokens.TryGetValue(token, out var peer) || peer.Role != role || peer.ProtocolVersion != 2 ||
                peer.ResumeUntilUtc is not null || !_matches.TryGetValue(peer, out var other) ||
                other.ResumeUntilUtc is not null || peer.Socket.State != WebSocketState.Open)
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

    public bool ObserveBattleMessage(RaidPeer peer, byte[] payload)
    {
        string? type;
        uint battleId = 0;
        uint turnId = 0;
        int messageCommand = -1;
        string? ownerRole = null;
        string? messageRole = null;
        try
        {
            using var document = System.Text.Json.JsonDocument.Parse(payload);
            var root = document.RootElement;
            if (root.ValueKind != System.Text.Json.JsonValueKind.Object ||
                !root.TryGetProperty("type", out var typeValue) || typeValue.ValueKind != System.Text.Json.JsonValueKind.String)
                return true;
            type = typeValue.GetString();
            if (root.TryGetProperty("battleId", out var battleIdValue)) battleIdValue.TryGetUInt32(out battleId);
            if (root.TryGetProperty("turnId", out var turnIdValue)) turnIdValue.TryGetUInt32(out turnId);
            if (root.TryGetProperty("command", out var commandValue)) commandValue.TryGetInt32(out messageCommand);
            if (root.TryGetProperty("ownerRole", out var ownerValue) && ownerValue.ValueKind == System.Text.Json.JsonValueKind.String)
                ownerRole = ownerValue.GetString();
            if (root.TryGetProperty("role", out var roleValue) && roleValue.ValueKind == System.Text.Json.JsonValueKind.String)
                messageRole = roleValue.GetString();
        }
        catch (System.Text.Json.JsonException)
        {
            return true;
        }

        if (peer.ProtocolVersion != 2 || type is null) return true;
        lock (_gate)
        {
            if (!_matches.TryGetValue(peer, out var other)) return true;
            if (type is "raid.battle.turn" or "raid.battle.command" or "raid.battle.commit")
            {
                peer.BattleActive = true;
                other.BattleActive = true;
                if (_battleTurnTimers.TryGetValue(peer, out var timer))
                {
                    var survivingPeerTurn = other.ResumeUntilUtc is DateTime resumeUntil && resumeUntil > DateTime.UtcNow;
                    if (type == "raid.battle.turn" && (peer.Role == "defender" || survivingPeerTurn) && battleId != 0 && turnId != 0 &&
                        (ownerRole is "defender" or "raider") &&
                        (timer.BattleId != battleId || timer.TurnId != turnId))
                    {
                        timer.BattleId = battleId;
                        timer.TurnId = turnId;
                        timer.OwnerRole = ownerRole;
                        timer.Running = true;
                        timer.SkipIssued = false;
                        timer.TimeoutPending = false;
                        timer.ForcedSwitchPending = false;
                        timer.DeadlineUtc = DateTime.UtcNow.AddSeconds(BattleTurnTimeoutSeconds);
                        timer.PausedSeconds = BattleTurnTimeoutSeconds;
                        timer.LastAnnouncedSeconds = -1;
                        timer.NotifyPending = true;
                    }
                    else if (type == "raid.battle.command" && battleId == timer.BattleId && turnId == timer.TurnId &&
                             messageRole == peer.Role && timer.Running &&
                             (messageRole == timer.OwnerRole || messageCommand == 7))
                    {
                        if (timer.DeadlineUtc is DateTime deadline && DateTime.UtcNow >= deadline)
                        {
                            timer.Running = false;
                            timer.DeadlineUtc = null;
                            timer.SkipIssued = true;
                            timer.TimeoutPending = true;
                            timer.ForcedSwitchPending = false;
                            timer.NotifyPending = false;
                            return false;
                        }
                        if (messageCommand == 7 && timer.DeadlineUtc is DateTime forcedSwitchDeadline)
                        {
                            timer.PausedSeconds = Math.Max(1,
                                (int)Math.Ceiling((forcedSwitchDeadline - DateTime.UtcNow).TotalSeconds));
                            timer.ForcedSwitchPending = true;
                        }
                        timer.Running = false;
                        timer.DeadlineUtc = null;
                        timer.NotifyPending = true;
                    }
                }
            }
            else if (type == "raid.battle.commit.ack" && peer.Role == "raider" &&
                     messageRole == "raider" && _battleTurnTimers.TryGetValue(peer, out var ackTimer) &&
                     ackTimer.ForcedSwitchPending && battleId == ackTimer.BattleId && turnId == ackTimer.TurnId)
            {
                /* Forced switch is a mandatory KO recovery inside the current speed
                 * event. Resume its remaining clock only after the remote runtime
                 * snapshot was applied and acknowledged. */
                ackTimer.ForcedSwitchPending = false;
                ResumeTurnTimer(ackTimer, DateTime.UtcNow);
            }
            else if (type is "raid.battle.result" or "raid.battle.abort")
            {
                peer.BattleActive = false;
                other.BattleActive = false;
                if (_battleTurnTimers.TryGetValue(peer, out var timer))
                {
                    timer.Running = false;
                    timer.DeadlineUtc = null;
                    timer.NotifyPending = false;
                    timer.SkipIssued = true;
                    timer.TimeoutPending = false;
                    timer.ForcedSwitchPending = false;
                }
                RemoveResumeToken(peer);
                RemoveResumeToken(other);
            }
        }
        return true;
    }

    public IReadOnlyList<BattleTurnUpdate> CollectBattleTurnUpdates(DateTime nowUtc)
    {
        var updates = new List<BattleTurnUpdate>();
        lock (_gate)
        {
            foreach (var timer in _battleTurnTimers.Values.Distinct())
            {
                if (!_matches.TryGetValue(timer.First, out var second) || !ReferenceEquals(second, timer.Second) ||
                    !_matches.TryGetValue(timer.Second, out var first) || !ReferenceEquals(first, timer.First))
                    continue;
                var firstOpen = timer.First.Socket.State == WebSocketState.Open;
                var secondOpen = timer.Second.Socket.State == WebSocketState.Open;
                var firstSuspended = timer.First.ResumeUntilUtc is DateTime firstUntil && firstUntil > nowUtc;
                var secondSuspended = timer.Second.ResumeUntilUtc is DateTime secondUntil && secondUntil > nowUtc;
                if ((!firstOpen && !firstSuspended) || (!secondOpen && !secondSuspended) || (!firstOpen && !secondOpen))
                {
                    PauseTurnTimer(timer, nowUtc);
                    continue;
                }

                if (!timer.Running)
                {
                    if (timer.TimeoutPending)
                    {
                        timer.TimeoutPending = false;
                        updates.Add(new BattleTurnUpdate(timer.First, timer.Second, "raid.battle.timeout",
                            timer.BattleId, timer.TurnId, timer.OwnerRole, 0, false));
                        continue;
                    }
                    if (timer.NotifyPending)
                    {
                        timer.NotifyPending = false;
                        timer.LastAnnouncedSeconds = 0;
                        updates.Add(new BattleTurnUpdate(timer.First, timer.Second, "raid.battle.timer",
                            timer.BattleId, timer.TurnId, timer.OwnerRole, 0, false));
                    }
                    continue;
                }
                if (timer.DeadlineUtc is not DateTime deadline) continue;
                var remainingSeconds = Math.Max(0, (int)Math.Ceiling((deadline - nowUtc).TotalSeconds));
                if (nowUtc >= deadline && !timer.SkipIssued)
                {
                    timer.Running = false;
                    timer.DeadlineUtc = null;
                    timer.SkipIssued = true;
                    timer.TimeoutPending = false;
                    timer.ForcedSwitchPending = false;
                    timer.NotifyPending = false;
                    timer.LastAnnouncedSeconds = 0;
                    updates.Add(new BattleTurnUpdate(timer.First, timer.Second, "raid.battle.timeout",
                        timer.BattleId, timer.TurnId, timer.OwnerRole, 0, false));
                    continue;
                }

                if (!timer.NotifyPending && timer.LastAnnouncedSeconds == remainingSeconds) continue;
                timer.NotifyPending = false;
                timer.LastAnnouncedSeconds = remainingSeconds;
                updates.Add(new BattleTurnUpdate(timer.First, timer.Second, "raid.battle.timer",
                    timer.BattleId, timer.TurnId, timer.OwnerRole, remainingSeconds, true));
            }
        }
        return updates;
    }

    private void PauseTurnTimer(BattleTurnTimer timer, DateTime nowUtc)
    {
        if (!timer.Running || timer.DeadlineUtc is not DateTime deadline) return;
        timer.PausedSeconds = Math.Max(1, (int)Math.Ceiling((deadline - nowUtc).TotalSeconds));
        timer.Running = false;
        timer.DeadlineUtc = null;
    }

    private static void ResumeTurnTimer(BattleTurnTimer timer, DateTime nowUtc)
    {
        if (timer.BattleId == 0 || timer.TurnId == 0 || timer.SkipIssued || timer.ForcedSwitchPending ||
            timer.PausedSeconds <= 0) return;
        timer.DeadlineUtc = nowUtc.AddSeconds(timer.PausedSeconds);
        timer.Running = true;
        timer.NotifyPending = true;
        timer.LastAnnouncedSeconds = -1;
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
                /* The disconnected UDP endpoint and its live peer endpoint must both
                 * be removed. A resumed pair binds fresh endpoints after reconnect. */
                RemoveUdpEndpointLocked(other);
                peer.ResumeUntilUtc = DateTime.UtcNow.AddSeconds(60);
                _resumeTokens[peer.ResumeToken] = peer;
                return (other.Socket.State == WebSocketState.Open ? other : null, true);
            }
            RemoveMatchLocked(peer, other);
            return (other.Socket.State == WebSocketState.Open ? other : null, false);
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
        var timer = new BattleTurnTimer(first, second);
        _battleTurnTimers[first] = timer;
        _battleTurnTimers[second] = timer;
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
        _battleTurnTimers.Remove(first);
        _battleTurnTimers.Remove(second);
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

public sealed record BattleTurnUpdate(RaidPeer First, RaidPeer Second, string Type,
    uint BattleId, uint TurnId, string OwnerRole, int RemainingSeconds, bool Active);

internal sealed class BattleTurnTimer(RaidPeer first, RaidPeer second)
{
    public RaidPeer First { get; private set; } = first;
    public RaidPeer Second { get; private set; } = second;
    public uint BattleId { get; set; }
    public uint TurnId { get; set; }
    public string OwnerRole { get; set; } = string.Empty;
    public DateTime? DeadlineUtc { get; set; }
    public int PausedSeconds { get; set; } = RaidRoomRegistry.BattleTurnTimeoutSeconds;
    public int LastAnnouncedSeconds { get; set; } = -1;
    public bool Running { get; set; }
    public bool NotifyPending { get; set; }
    public bool SkipIssued { get; set; }
    public bool TimeoutPending { get; set; }
    public bool ForcedSwitchPending { get; set; }

    public void ReplacePeer(RaidPeer oldPeer, RaidPeer newPeer)
    {
        if (ReferenceEquals(First, oldPeer)) First = newPeer;
        if (ReferenceEquals(Second, oldPeer)) Second = newPeer;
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
