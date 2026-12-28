[CmdletBinding()]
param(
    [string]$InstallRoot = 'C:\DW3Multiplayer',
    [int]$TcpPort = 7443,
    [int]$UdpPort = 7444
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this script from PowerShell as Administrator.'
}

$branch = 'battle-multiplayer'
$repo = Join-Path $InstallRoot 'source'
$project = Join-Path $repo 'multiplayer\server\src\Dw3.Multiplayer.Server\Dw3.Multiplayer.Server.csproj'
$live = Join-Path $InstallRoot 'publish'
$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$stage = Join-Path $InstallRoot "publish-$timestamp"
$backupDir = Join-Path $InstallRoot 'backups'
$exeName = 'dw3-multiplayer-server.exe'
$liveExe = Join-Path $live $exeName

if (-not (Test-Path (Join-Path $repo '.git'))) { throw "Git checkout not found: $repo" }
if (-not (Test-Path $project)) { throw "Server project not found: $project" }
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { throw 'Git is not installed or not in PATH.' }
if (-not (Get-Command dotnet -ErrorAction SilentlyContinue)) { throw '.NET SDK is not installed or not in PATH.' }

$dirty = git -C $repo status --porcelain
if ($LASTEXITCODE -ne 0) { throw 'Could not inspect the VPS Git working tree.' }
if ($dirty) {
    git -C $repo status --short
    throw 'VPS source checkout has local changes. Resolve or preserve them before updating.'
}

$fetchSpec = "refs/heads/${branch}:refs/remotes/origin/${branch}"
git -C $repo fetch origin $fetchSpec
if ($LASTEXITCODE -ne 0) { throw "Could not fetch origin/$branch." }

$localBranch = git -C $repo branch --list $branch
if ($localBranch) {
    git -C $repo switch $branch
} else {
    git -C $repo switch --track -c $branch "origin/$branch"
}
if ($LASTEXITCODE -ne 0) { throw "Could not switch VPS checkout to $branch." }

git -C $repo pull --ff-only origin $branch
if ($LASTEXITCODE -ne 0) { throw "Could not fast-forward VPS checkout to origin/$branch." }

$sdkList = dotnet --list-sdks
if ($LASTEXITCODE -ne 0 -or -not ($sdkList | Where-Object { $_ -match '^10\.' })) {
    throw '.NET 10 SDK is required to publish this server project.'
}

dotnet publish $project `
    --configuration Release `
    --runtime win-x64 `
    --self-contained true `
    -p:PublishSingleFile=true `
    -p:IncludeNativeLibrariesForSelfExtract=true `
    --output $stage
if ($LASTEXITCODE -ne 0) { throw 'dotnet publish failed; the currently running server was left alone.' }
$newExe = Join-Path $stage $exeName
if (-not (Test-Path $newExe)) { throw "Published server executable not found: $newExe" }

$tcpRuleName = if ($TcpPort -eq 7443) { 'DW3MultiplayerWSS7443' } else { "DW3MultiplayerTCP$TcpPort" }
if (-not (Get-NetFirewallRule -Name $tcpRuleName -ErrorAction SilentlyContinue)) {
    New-NetFirewallRule `
        -Name $tcpRuleName `
        -DisplayName "DW3 Multiplayer TCP $TcpPort" `
        -Direction Inbound `
        -Protocol TCP `
        -LocalPort $TcpPort `
        -Action Allow `
        -Profile Any | Out-Null
} else {
    Enable-NetFirewallRule -Name $tcpRuleName
}

$udpRuleName = "DW3MultiplayerUDP$UdpPort"
if (-not (Get-NetFirewallRule -Name $udpRuleName -ErrorAction SilentlyContinue)) {
    New-NetFirewallRule `
        -Name $udpRuleName `
        -DisplayName "DW3 Multiplayer UDP $UdpPort" `
        -Direction Inbound `
        -Protocol UDP `
        -LocalPort $UdpPort `
        -Action Allow `
        -Profile Any | Out-Null
} else {
    Enable-NetFirewallRule -Name $udpRuleName
}

New-Item -ItemType Directory -Path $live -Force | Out-Null
New-Item -ItemType Directory -Path $backupDir -Force | Out-Null
$backupExe = $null
if (Test-Path $liveExe) {
    $backupExe = Join-Path $backupDir "dw3-multiplayer-server-$timestamp.exe"
    Copy-Item $liveExe $backupExe
}

$env:ASPNETCORE_URLS = "http://0.0.0.0:$TcpPort"
$env:DW3_MP_UDP_PORT = "$UdpPort"
$env:ASPNETCORE_ENVIRONMENT = 'Production'
$stdoutLog = Join-Path $InstallRoot "server-$timestamp.stdout.log"
$stderrLog = Join-Path $InstallRoot "server-$timestamp.stderr.log"
$serverProcess = $null
$healthy = $false

try {
    $oldProcesses = Get-Process -Name 'dw3-multiplayer-server' -ErrorAction SilentlyContinue
    if ($oldProcesses) {
        $oldProcesses | Stop-Process -Force
        Start-Sleep -Seconds 2
    }

    Copy-Item $newExe $liveExe -Force
    $serverProcess = Start-Process `
        -FilePath $liveExe `
        -WorkingDirectory $live `
        -PassThru `
        -RedirectStandardOutput $stdoutLog `
        -RedirectStandardError $stderrLog

    for ($attempt = 0; $attempt -lt 30; $attempt++) {
        Start-Sleep -Seconds 1
        try {
            $health = Invoke-RestMethod -Uri "http://127.0.0.1:$TcpPort/healthz" -TimeoutSec 2
            if ($health.status -eq 'ok' -and [int]$health.udpPort -eq $UdpPort) {
                $healthy = $true
                break
            }
        } catch {
            # Give Kestrel and the UDP relay time to start.
        }
        $serverProcess.Refresh()
        if ($serverProcess.HasExited) { break }
    }
    if (-not $healthy) { throw "New server did not become healthy. Check $stdoutLog and $stderrLog." }
} catch {
    $deploymentError = $_
    if ($serverProcess) { Stop-Process -Id $serverProcess.Id -Force -ErrorAction SilentlyContinue }
    if ($backupExe -and (Test-Path $backupExe)) {
        try {
            Copy-Item $backupExe $liveExe -Force
            $rollbackStdout = Join-Path $InstallRoot "server-$timestamp.rollback.stdout.log"
            $rollbackStderr = Join-Path $InstallRoot "server-$timestamp.rollback.stderr.log"
            Start-Process -FilePath $liveExe -WorkingDirectory $live -RedirectStandardOutput $rollbackStdout -RedirectStandardError $rollbackStderr | Out-Null
            Write-Warning "Restored the previous server executable. Rollback logs: $rollbackStdout and $rollbackStderr"
        } catch {
            Write-Warning "Automatic rollback could not start the previous executable: $_"
        }
    }
    throw $deploymentError
}

Write-Host "Server updated from origin/$branch and running as PID $($serverProcess.Id)."
Write-Host "Health: http://127.0.0.1:$TcpPort/healthz"
Write-Host "UDP listener: $UdpPort; log: $stdoutLog"
Write-Host "If the VPS provider has a separate firewall, allow inbound TCP $TcpPort and UDP $UdpPort there too."
