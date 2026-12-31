using System.Net.WebSockets;

public sealed class BattleTurnTimerService(
    RaidRoomRegistry rooms,
    ILogger<BattleTurnTimerService> logger) : BackgroundService
{
    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(250));
        while (await timer.WaitForNextTickAsync(stoppingToken))
        {
            foreach (var update in rooms.CollectBattleTurnUpdates(DateTime.UtcNow))
            {
                var message = new
                {
                    type = update.Type,
                    battleId = update.BattleId,
                    sequence = update.TurnId,
                    turnId = update.TurnId,
                    ownerRole = update.OwnerRole,
                    remainingSeconds = update.RemainingSeconds,
                    active = update.Active
                };

                try
                {
                    var sends = new List<Task>(2);
                    if (update.First.Socket.State == WebSocketState.Open)
                        sends.Add(update.First.SendJsonAsync(message, stoppingToken));
                    if (update.Second.Socket.State == WebSocketState.Open)
                        sends.Add(update.Second.SendJsonAsync(message, stoppingToken));
                    if (sends.Count > 0) await Task.WhenAll(sends);
                    if (update.Type == "raid.battle.timeout")
                        logger.LogInformation(
                            "PvP turn timed out and was skipped: battleId={BattleId}, turnId={TurnId}, ownerRole={OwnerRole}",
                            update.BattleId, update.TurnId, update.OwnerRole);
                }
                catch (Exception ex) when (ex is WebSocketException or OperationCanceledException or
                                           ObjectDisposedException or InvalidOperationException)
                {
                    if (!stoppingToken.IsCancellationRequested)
                        logger.LogDebug(ex,
                            "Could not send PvP turn timer update: battleId={BattleId}, turnId={TurnId}, type={Type}",
                            update.BattleId, update.TurnId, update.Type);
                }
            }
        }
    }
}
