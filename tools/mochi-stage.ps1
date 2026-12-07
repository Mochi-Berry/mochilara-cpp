# Stage a MochiLara lane release into storage/mochi (gitignored).
# Usage:  powershell -File tools/mochi-stage.ps1 -Source E:\bcf\mochilara
param(
    [Parameter(Mandatory = $true)] [string] $Source,
    [string] $Destination = "storage/mochi"
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $Source)) { throw "source not found: $Source" }
if (-not (Test-Path $Destination)) { New-Item -ItemType Directory -Path $Destination | Out-Null }

# Copy only the lane's runtime files; never LaravelCpp's own tree.
$items = @("mochi_modules", "mochi", "node_modules\mochilara")
foreach ($item in $items) {
    $from = Join-Path $Source $item
    if (Test-Path $from) {
        Copy-Item -Recurse -Force $from (Join-Path $Destination (Split-Path $item -Leaf))
    }
}

Write-Host "staged lane release into $Destination"
