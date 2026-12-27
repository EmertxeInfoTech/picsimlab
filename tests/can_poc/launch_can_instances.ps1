param(
    [ValidateRange(1, 18)]
    [int]$Target = 3,

    [string]$ExecutablePath = (
        Join-Path $PSScriptRoot '..\..\picsimlab_win64\picsimlab.exe'
    )
)

$ErrorActionPreference = "Stop"

$exe = (Resolve-Path -LiteralPath $ExecutablePath).ProviderPath

$workspace = (
    Resolve-Path -LiteralPath (
        Join-Path $PSScriptRoot 'workspaces\uno_500k_continuous.pzw'
    )
).ProviderPath

$existing = @(Get-Process -Name picsimlab -ErrorAction SilentlyContinue)

if ($existing.Count -ge $Target) {
    throw "Current instance count is already at or above target."
}

for ($i = $existing.Count; $i -lt $Target; $i++) {

    Write-Host "Launching instance $i..."

    $log = "$env:APPDATA\picsimlab\picsimlab_log$i.txt"

    if (Test-Path $log) {
        throw "Unexpected existing log for instance $i."
    }

    Start-Process -FilePath $exe `
        -WorkingDirectory (Split-Path $exe) `
        -ArgumentList ('"{0}"' -f $workspace)

    $ready = $false

    for ($wait = 0; $wait -lt 45; $wait++) {

        Start-Sleep -Seconds 1

        if (Test-Path $log) {

            $line = Get-Content -LiteralPath $log -Tail 20 |
                Select-String '\[CAN PoC\] Continuous running \| Bitrate: 500000 .*Errors: 0' |
                Select-Object -Last 1

            if ($line) {
                $ready = $true
                break
            }
        }
    }

    if (-not $ready) {
        throw "Instance $i failed to initialize."
    }

    if (@(Get-Process -Name picsimlab).Count -ne ($i + 1)) {
        throw "Unexpected process count."
    }

    Write-Host "Instance $i verified successfully."

    Start-Sleep -Seconds 2
}

Write-Host "All $Target instances are running."

Get-Process -Name picsimlab |
    Select-Object Id, MainWindowTitle |
    Format-Table -AutoSize