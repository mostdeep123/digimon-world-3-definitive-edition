$ErrorActionPreference = "Stop"

$serverRoot = Split-Path -Parent $PSScriptRoot
$project = Join-Path $serverRoot "src\Dw3.Multiplayer.Server\Dw3.Multiplayer.Server.csproj"

$env:ASPNETCORE_ENVIRONMENT = "Development"
$env:ASPNETCORE_URLS = "http://127.0.0.1:5080"
$env:DW3_MP_UDP_PORT = "5081"

dotnet run --project $project
