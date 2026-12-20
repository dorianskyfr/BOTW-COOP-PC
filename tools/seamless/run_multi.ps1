# Starts N local Savage Wind Co-op instances (instance 0 hosts, the others join over 127.0.0.1),
# each with its own data folder and save copy, then samples CPU / RAM / GPU every 2 s.
# Test tools used (documented in the evidence): SAVAGEWIND_TEST_WARP, SAVAGEWIND_INPUT, SAVAGEWIND_WINDOW_SHOT_AT.
param([string]$Name = "duo1", [int]$Count = 2, [int]$Seconds = 300, [string]$Warp = "plateau",
      [string]$Code = "seamless-local-test", [string]$ShotAt = "3000,6000,9000", [int]$StaggerSec = 0)
$ErrorActionPreference = "Stop"
$sw   = $(if ($env:SEAMLESS_SW_DIR) { $env:SEAMLESS_SW_DIR } else { Join-Path $PSScriptRoot "..\..\..\sw071\Savage Wind" })
$coop = "$sw\Co-op"
$root = "$(Join-Path $PSScriptRoot "..\..\..\runs")\$Name"
$procs = @()
for ($i = 0; $i -lt $Count; $i++) {
    $run = "$root\p$i"
    New-Item -ItemType Directory -Force "$run\save", "$run\build\frames" | Out-Null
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
    $env:SAVAGEWIND_WINDOW_SHOT_AT   = $ShotAt
    $env:SAVAGEWIND_COOP_CODE        = $Code
    $env:SAVAGEWIND_COOP_NAME        = "Test$i"
    if ($i -eq 0) { $env:SAVAGEWIND_COOP_PORT = "47000"; $env:SAVAGEWIND_COOP_PEER = "" }
    else          { $env:SAVAGEWIND_COOP_PORT = "";      $env:SAVAGEWIND_COOP_PEER = "127.0.0.1:47000" }
    if (-not $env:PATH.StartsWith("$sw;")) { $env:PATH = "$sw;$env:PATH" }
    $procs += Start-Process -FilePath "$coop\savagewind.exe" -ArgumentList "`"$sw\extracted`"","--play" `
        -WorkingDirectory $run -PassThru -RedirectStandardError "$run\savagewind.log" -RedirectStandardOutput "$run\stdout.log"
    if ($StaggerSec) { Start-Sleep -Seconds $StaggerSec }
}
$csv = "$root\resources.csv"
"t,inst,cpu_pct,ws_mb,private_mb,gpu_pct,vram_total_mb" | Out-File $csv -Encoding utf8
$cores = [Environment]::ProcessorCount
$prev = @{}; $t0 = Get-Date
while (((Get-Date) - $t0).TotalSeconds -lt $Seconds -and ($procs | ? { -not $_.HasExited })) {
    Start-Sleep -Seconds 2
    $now = Get-Date
    $g = (& nvidia-smi --query-gpu=utilization.gpu,memory.used --format=csv,noheader,nounits) -split ','
    for ($i = 0; $i -lt $Count; $i++) {
        $p = $procs[$i]; if ($p.HasExited) { continue }
        $p.Refresh(); $cpu = $p.TotalProcessorTime.TotalSeconds
        $pct = 0; if ($prev[$i]) { $pct = [math]::Round(100 * ($cpu - $prev[$i].cpu) / (($now - $prev[$i].t).TotalSeconds * $cores), 1) }
        $prev[$i] = @{ cpu = $cpu; t = $now }
        "{0},{1},{2},{3},{4},{5},{6}" -f [math]::Round(($now - $t0).TotalSeconds,1), $i, $pct,
            [math]::Round($p.WorkingSet64/1MB), [math]::Round($p.PrivateMemorySize64/1MB), $g[0].Trim(), $g[1].Trim() | Out-File $csv -Append -Encoding utf8
    }
}
for ($i = 0; $i -lt $Count; $i++) {
    $p = $procs[$i]; $early = $p.HasExited
    if (-not $early) { Stop-Process -Id $p.Id -Force }
    "p$i exitedEarly=$early code=$($p.ExitCode)"
}
