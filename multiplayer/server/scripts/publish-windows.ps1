param(
    [string]$RuntimeIdentifier = "win-x64"
)

$ErrorActionPreference = "Stop"

$serverRoot = Split-Path -Parent $PSScriptRoot
$project = Join-Path $serverRoot "src\Dw3.Multiplayer.Server\Dw3.Multiplayer.Server.csproj"
$output = Join-Path $serverRoot "artifacts\$RuntimeIdentifier"

dotnet publish $project `
    --configuration Release `
    --runtime $RuntimeIdentifier `
    --self-contained true `
    --property:PublishSingleFile=true `
    --property:IncludeNativeLibrariesForSelfExtract=true `
    --output $output

Write-Host "Published server to $output"
