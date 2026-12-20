param([string]$Name = "solo1", [int]$Seconds = 240, [string]$Warp = "plateau")
$ErrorActionPreference = "Stop"
$sw   = $(if ($env:SEAMLESS_SW_DIR) { $env:SEAMLESS_SW_DIR } else { Join-Path $PSScriptRoot "..\..\..\sw071\Savage Wind" })
$coop = "$sw\Co-op"
$run  = "$(Join-Path $PSScriptRoot "..\..\..\runs")\$Name"
New-Item -ItemType Directory -Force "$run\save" | Out-Null
Copy-Item "$coop\play\savagewind.ini" "$run\savagewind.ini" -Force
Copy-Item "$coop\play\save\*" "$run\save" -Recurse -Force
foreach ($d in "colour-luts","cache") { if (Test-Path "$coop\play\$d") { Copy-Item "$coop\play\$d" "$run" -Recurse -Force } }
Copy-Item "$coop\play\*.ttf" $run -Force

$env:SAVAGEWIND_DATA_ROOT        = $run
$env:SAVAGEWIND_DEFAULT_SAVE_DIR = "$run\save"
$env:SAVAGEWIND_SAVE_DIR         = "$run\save"
$env:SAVAGEWIND_SETTINGS         = "$run\savagewind.ini"
$env:SAVAGEWIND_GAME_LIB         = "$sw\extracted\swgame.dll"
$env:SAVAGEWIND_DLL_DIR          = $sw
$env:SAVAGEWIND_NO_LAUNCHER      = "1"
$env:SAVAGEWIND_ROMFS_OVERLAY    = "$coop\local\overlay"
$env:SWMM_MODS                   = "0"
$env:SAVAGEWIND_TEST_WARP        = $Warp
$env:SAVAGEWIND_INPUT            = "900:A:8,1400:A:8,1900:A:8"
$env:PATH = "$sw;$env:PATH"

$p = Start-Process -FilePath "$coop\savagewind.exe" -ArgumentList "`"$sw\extracted`"","--play" `
     -WorkingDirectory $run -PassThru -RedirectStandardError "$run\savagewind.log" -RedirectStandardOutput "$run\stdout.log"
$csv = "$run\resources.csv"
"t,cpu_pct,ws_mb,private_mb,gpu_pct,vram_mb" | Out-File $csv -Encoding utf8
$cores = [Environment]::ProcessorCount
$prev = $null; $t0 = Get-Date
while (((Get-Date) - $t0).TotalSeconds -lt $Seconds -and -not $p.HasExited) {
    Start-Sleep -Seconds 2
    $p.Refresh()
    $cpu = $p.TotalProcessorTime.TotalSeconds
    $now = (Get-Date)
    if ($prev) { $pct = [math]::Round(100 * ($cpu - $prev.cpu) / (($now - $prev.t).TotalSeconds * $cores), 1) } else { $pct = 0 }
    $prev = @{ cpu = $cpu; t = $now }
    $g = (& nvidia-smi --query-gpu=utilization.gpu,memory.used --format=csv,noheader,nounits) -split ','
    "{0},{1},{2},{3},{4},{5}" -f [math]::Round(($now - $t0).TotalSeconds,1), $pct,
        [math]::Round($p.WorkingSet64/1MB), [math]::Round($p.PrivateMemorySize64/1MB), $g[0].Trim(), $g[1].Trim() | Out-File $csv -Append -Encoding utf8
}
$early = $p.HasExited
if (-not $early) { Stop-Process -Id $p.Id -Force }
"done $Name exitedEarly=$early code=$($p.ExitCode)"
