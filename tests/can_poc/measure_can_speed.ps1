param(
    [int]$Target = 3,
    [int]$DurationSeconds = 75,
    [int]$Bitrate = 500000
)

$processes = @(Get-Process -Name picsimlab -ErrorAction Stop)

if ($processes.Count -ne $Target) {
    throw "Expected exactly $Target PICSimLab instances."
}

$states = @{}

for ($i = 0; $i -lt $Target; $i++) {
    $states[$i] = @{
        Previous = $null
        FirstFrames = $null
        LastFrames = $null
        FirstTime = $null
        LastTime = $null
        Updates = 0
    }
}

Write-Host "Monitoring $Target instances for $DurationSeconds seconds..."

$timer = [System.Diagnostics.Stopwatch]::StartNew()

while ($timer.Elapsed.TotalSeconds -lt $DurationSeconds) {

    for ($i = 0; $i -lt $Target; $i++) {

        $log = "$env:APPDATA\picsimlab\picsimlab_log$i.txt"

        $line = Get-Content -LiteralPath $log -Tail 20 |
            Select-String '\[CAN PoC\] (Continuous (running|stopped|failed)|Timer initialization failed)' |
            Select-Object -Last 1 -ExpandProperty Line

        $match = [regex]::Match(
            [string]$line,
            "Continuous running \| Bitrate: $Bitrate .*Completed: (\d+) \| ACKed: (\d+) \| Errors: (\d+)"
        )

        if (-not $match.Success) {
            throw "Invalid CAN status in instance $i."
        }

        $frames = [long]$match.Groups[1].Value
        $acked = [long]$match.Groups[2].Value
        $errors = [long]$match.Groups[3].Value

        if ($errors -ne 0 -or $frames -ne $acked) {
            throw "CAN error in instance $i."
        }

        $state = $states[$i]

        if ($null -eq $state.Previous) {

            $state.Previous = $frames

        } elseif ($frames -lt $state.Previous) {

            throw "Frame counter reset in instance $i."

        } elseif ($frames -gt $state.Previous) {

            $now = $timer.Elapsed.TotalSeconds

            if ($state.Updates -eq 0) {
                $state.FirstFrames = $frames
                $state.FirstTime = $now
            }

            $state.LastFrames = $frames
            $state.LastTime = $now
            $state.Updates++
            $state.Previous = $frames
        }
    }

    Start-Sleep -Milliseconds 500
}

$results = for ($i = 0; $i -lt $Target; $i++) {

    $state = $states[$i]

    if ($state.Updates -lt 2) {
        throw "Insufficient frame updates in instance $i."
    }

    $simSeconds = ($state.LastFrames - $state.FirstFrames) / 1000.0
    $wallSeconds = $state.LastTime - $state.FirstTime

    [PSCustomObject]@{
        Instance = $i
        LogUpdates = $state.Updates
        SimulatedSeconds = [math]::Round($simSeconds, 3)
        WallSeconds = [math]::Round($wallSeconds, 3)
        SimulationSpeed = [math]::Round(
            $simSeconds / $wallSeconds, 4
        )
    }
}

$results | Format-Table -AutoSize

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"

$csv = "$env:USERPROFILE\can_poc_benchmark_results\Uno-${Target}Instances-Speed-${Bitrate}_$stamp.csv"

New-Item -ItemType Directory -Force `
    -Path (Split-Path -Parent $csv) |
    Out-Null

$results | Export-Csv $csv -NoTypeInformation

Write-Host "Results saved to: $csv"
