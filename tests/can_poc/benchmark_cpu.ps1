
param(
    [Parameter(Mandatory = $true)]
    [string]$Configuration,

    [ValidateRange(1, 16)]
    [int]$ExpectedInstances = 1,

    [ValidateRange(1, 100)]
    [int]$Runs = 5,

    [ValidateRange(1, 3600)]
    [int]$DurationSeconds = 60,

    [ValidateRange(0, 600)]
    [int]$WarmupSeconds = 20,

    [string]$OutputDirectory =
        "$env:USERPROFILE\can_poc_benchmark_results"
)

$ErrorActionPreference = "Stop"

$processes = @(
    Get-Process -Name picsimlab |
        Sort-Object StartTime, Id
)

if ($processes.Count -ne $ExpectedInstances) {
    throw "Expected $ExpectedInstances PICSimLab instance(s), found $($processes.Count)."
}

$processIds = @(
    $processes | ForEach-Object { $_.Id }
)

$logicalProcessors = (
    Get-CimInstance Win32_ComputerSystem
).NumberOfLogicalProcessors

New-Item -ItemType Directory `
    -Force -Path $OutputDirectory |
    Out-Null

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"

$csv = Join-Path $OutputDirectory `
    "${Configuration}_${stamp}.csv"

$summaryCsv = Join-Path $OutputDirectory `
    "${Configuration}_${stamp}_summary.csv"

$results = @()

Write-Host ""
Write-Host "Configuration: $Configuration"
Write-Host "Process IDs: $processIds"
Write-Host "Logical processors: $logicalProcessors"
Write-Host "Runs: $Runs"
Write-Host "Duration per run: $DurationSeconds seconds"
Write-Host "Warm-up: $WarmupSeconds seconds"
Write-Host ""

Read-Host "Confirm PICSimLab configuration and press Enter" |
    Out-Null

Start-Sleep -Seconds $WarmupSeconds

for ($run = 1; $run -le $Runs; $run++) {

    Write-Host ""
    Write-Host "Running test $run of $Runs..."

    $cpuStart = @{}

    foreach ($processId in $processIds) {

        $cpuStart[$processId] = (
            Get-Process -Id $processId
        ).CPU
    }

    $timer = [System.Diagnostics.Stopwatch]::StartNew()

    Start-Sleep -Seconds $DurationSeconds

    $endProcesses = @(
        foreach ($processId in $processIds) {
            Get-Process -Id $processId
        }
    )

    $timer.Stop()

    $elapsed = $timer.Elapsed.TotalSeconds

    $runResults = for (
        $i = 0;
        $i -lt $ExpectedInstances;
        $i++
    ) {

        $process = $endProcesses[$i]

        $cpuTime =
            $process.CPU - $cpuStart[$process.Id]

        $cpuPerSecond = $cpuTime / $elapsed

        [PSCustomObject]@{
            Configuration = $Configuration
            Run = $run
            Instance = $i
            ProcessID = $process.Id

            WallTime_s = [math]::Round(
                $elapsed, 3
            )

            CPUTime_s = [math]::Round(
                $cpuTime, 6
            )

            CPUTimePerWallSecond = [math]::Round(
                $cpuPerSecond, 6
            )

            CoreEquivalent_Percent = [math]::Round(
                100 * $cpuPerSecond, 3
            )

            CPU_Percent = [math]::Round(
                100 * $cpuPerSecond /
                $logicalProcessors, 3
            )

            Memory_MiB = [math]::Round(
                $process.WorkingSet64 / 1MB, 2
            )
        }
    }

    $results += $runResults

    $runResults |
        Export-Csv $csv -Append -NoTypeInformation

    $runResults | Format-Table -AutoSize

    $combined = (
        $runResults |
        Measure-Object CPUTimePerWallSecond -Sum
    ).Sum

    Write-Host "Combined CPU-s per wall second: $combined"
}

$summary = $results |
    Group-Object Instance |
    ForEach-Object {

        $values = @(
            $_.Group.CPUTimePerWallSecond
        )

        $stats = $values |
            Measure-Object -Average -Minimum -Maximum

        $mean = $stats.Average

        $sd = $null

        if ($values.Count -gt 1) {

            $sumSquares = 0.0

            foreach ($value in $values) {

                $sumSquares += [math]::Pow(
                    $value - $mean, 2
                )
            }

            $sd = [math]::Round(
                [math]::Sqrt(
                    $sumSquares /
                    ($values.Count - 1)
                ), 6
            )
        }

        [PSCustomObject]@{
            Configuration = $Configuration
            Instance = $_.Name
            Runs = $values.Count

            Mean_CPU_s_per_s = [math]::Round(
                $mean, 6
            )

            Minimum = $stats.Minimum
            Maximum = $stats.Maximum
            Sample_SD = $sd
        }
    }

Write-Host ""
Write-Host "========== SUMMARY =========="

$summary | Format-Table -AutoSize

$summary |
    Export-Csv $summaryCsv -NoTypeInformation

Write-Host ""
Write-Host "Raw results: $csv"
Write-Host "Summary: $summaryCsv"
Write-Host "Record the displayed simulation speed of each instance."
