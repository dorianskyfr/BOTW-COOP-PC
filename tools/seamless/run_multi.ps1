# Starts N local Savage Wind Co-op instances (instance 0 hosts, the others join over 127.0.0.1), each with its own
# data folder and save copy, then samples CPU / RAM / GPU every 2 s.
# Test tools used (documented in the evidence): SAVAGEWIND_TEST_WARP, SAVAGEWIND_INPUT, SAVAGEWIND_WINDOW_SHOT_AT.
#   -Saves "a.sav;b.sav"  instance i starts from that game_data.sav (copied into every slot of its save copy; an empty
#                         entry keeps the profile's save)
#   -Warp ""              no warp
#   -Keys                 the scripted input (SAVAGEWIND_INPUT)
#   -Langs "fr;en"        instance i's text language (its voices follow it); an empty entry keeps the profile's
#   -Only I               starts instance I alone, on its existing folder, and returns: a player who comes back
#   -Audio                each instance records its sound to its folder (audio.wav)
#   -Exe                  the program (default: this repository's build\coop-dist\Co-op\savagewind.exe, else the installed co-op one)
#   -Overlay              another prepared overlay than the installed one
#   -Keep                 an instance folder that exists is reused as it is (save, journal)
#   -RestartAt S -RestartWho I [-RestartAfter D]  instance I is stopped at S seconds and started again D seconds later
#                         (default 20), same folder: a reconnect test
#   -Port P             the port the host listens on (47000; another one while a launcher is open on this PC)
#   -PeerPort P           the others join over port P: pilot/udp_lag.py there is a slow, lossy line to the host
#   -Ini "key=value;..."  settings of every instance (coop_share_inv=1)
param([string]$Name = "duo1", [int]$Count = 2, [int]$Seconds = 300, [string]$Warp = "plateau",
      [string]$Code = "seamless-local-test", [string]$ShotAt = "3000,6000,9000", [int]$StaggerSec = 0,
      [string]$Saves = "", [string]$Exe = "", [switch]$Keep, [string]$Keys = "900:A:8,1400:A:8,1900:A:8",
      [int]$RestartAt = 0, [int]$RestartWho = 1, [int]$RestartAfter = 20,
      [string]$Langs = "", [string]$Overlay = "", [switch]$Audio, [int]$Only = -1,
      [ValidateRange(0,65528)][int]$ControlBase = 0,
      [int]$Port = 47000, [int]$PeerPort = 0, [string]$Ini = "")
$ErrorActionPreference = "Stop"
if (-not $PeerPort) { $PeerPort = $Port }
$sw   = $(if ($env:SEAMLESS_SW_DIR) { $env:SEAMLESS_SW_DIR } else { Join-Path $PSScriptRoot "..\..\..\sw071\Savage Wind" })
$coop = "$sw\Co-op"
$root = "$(Join-Path $PSScriptRoot "..\..\..\runs")\$Name"
if (-not $Exe) {
    $built = Join-Path $PSScriptRoot "..\..\build\coop-dist\Co-op\savagewind.exe"
    $Exe = if (Test-Path $built) { (Resolve-Path $built).Path } else { "$coop\savagewind.exe" }
}
$saveList = @(if ($Saves) { $Saves.Split(';') })
"program: $Exe"

function Start-Instance([int]$i, [bool]$reuse) {
    $run = "$root\p$i"
    New-Item -ItemType Directory -Force "$run\save", "$run\build\frames" | Out-Null
    if (-not $reuse) {
        Copy-Item "$coop\play\savagewind.ini" "$run\savagewind.ini" -Force
        Copy-Item "$coop\play\save\*" "$run\save" -Recurse -Force
        if ($i -lt $saveList.Count -and $saveList[$i]) {
            Get-ChildItem "$run\save" -Recurse -Filter game_data.sav | % { Copy-Item $saveList[$i] $_.FullName -Force }
        }
        foreach ($d in "colour-luts", "cache") { if (Test-Path "$coop\play\$d") { Copy-Item "$coop\play\$d" "$run" -Recurse -Force } }
        Copy-Item "$coop\play\*.ttf" $run -Force
        foreach ($kv in $Ini.Split(";", [StringSplitOptions]::RemoveEmptyEntries)) {
            $k = $kv.Split("=")[0].Trim()
            $rest = @(Get-Content "$run\savagewind.ini" | ? { $_ -notmatch "^$([regex]::Escape($k))\s*=" })
            $rest + $kv | Set-Content "$run\savagewind.ini" -Encoding ascii
        }
        $lang = @($Langs.Split(";"))[$i]
        if ($lang) {
            (Get-Content "$run\savagewind.ini") -replace "^text_language\s*=.*", "text_language = $lang" |
                Set-Content "$run\savagewind.ini" -Encoding ascii
        }
    }
    if (Test-Path "$run\savagewind.log") {
        Move-Item "$run\savagewind.log" "$run\savagewind.$((Get-Date).ToString('HHmmss')).log" -Force
    }
    $env:SAVAGEWIND_AUDIO_WAV        = $(if ($Audio) { "$run\audio.wav" } else { $null })
    $env:SAVAGEWIND_DATA_ROOT        = $run
    $env:SAVAGEWIND_DEFAULT_SAVE_DIR = "$run\save"
    $env:SAVAGEWIND_SAVE_DIR         = "$run\save"
    $env:SAVAGEWIND_SETTINGS         = "$run\savagewind.ini"
    $env:SAVAGEWIND_GAME_LIB         = "$sw\extracted\swgame.dll"
    $env:SAVAGEWIND_DLL_DIR          = $sw
    $env:SAVAGEWIND_NO_LAUNCHER      = "1"
    $env:SAVAGEWIND_ROMFS_OVERLAY    = $(if ($Overlay) { $Overlay } else { "$coop\local\overlay" })
    $env:SWMM_MODS                   = "0"
    $env:SAVAGEWIND_TEST_WARP        = $Warp
    # Optional developer loopback socket per instance, including after restart.
    if ($ControlBase) { $env:SAVAGEWIND_CONTROL = [string]($ControlBase + $i) }
    $env:SAVAGEWIND_INPUT            = $Keys
    $env:SAVAGEWIND_WINDOW_SHOT_AT   = $ShotAt
    $env:SAVAGEWIND_COOP_CODE        = $Code
    $env:SAVAGEWIND_COOP_NAME        = "Test$i"
    if ($i -eq 0) { $env:SAVAGEWIND_COOP_PORT = "$Port"; $env:SAVAGEWIND_COOP_PEER = "" }
    else          { $env:SAVAGEWIND_COOP_PORT = "";      $env:SAVAGEWIND_COOP_PEER = "127.0.0.1:$PeerPort" }
    if (-not $env:PATH.StartsWith("$sw;")) { $env:PATH = "$sw;$env:PATH" }
    Start-Process -FilePath $Exe -ArgumentList "`"$sw\extracted`"", "--play" -WorkingDirectory $run -PassThru `
        -RedirectStandardError "$run\savagewind.log" -RedirectStandardOutput "$run\stdout.log"
}

if ($Only -ge 0) { Start-Instance $Only (Test-Path "$root\p$Only\save"); return }
$procs = @{}
for ($i = 0; $i -lt $Count; $i++) {
    $procs[$i] = Start-Instance $i ($Keep -and (Test-Path "$root\p$i\save"))
    if ($StaggerSec) { Start-Sleep -Seconds $StaggerSec }
}
$csv = "$root\resources.csv"
"t,inst,cpu_pct,ws_mb,private_mb,gpu_pct,vram_total_mb" | Out-File $csv -Encoding utf8
$cores = [Environment]::ProcessorCount
$prev = @{}; $t0 = Get-Date; $restartState = 0
while (((Get-Date) - $t0).TotalSeconds -lt $Seconds) {
    Start-Sleep -Seconds 2
    $now = Get-Date; $el = ($now - $t0).TotalSeconds
    if ($RestartAt -and $restartState -eq 0 -and $el -ge $RestartAt) {
        Stop-Process -Id $procs[$RestartWho].Id -Force; $restartState = 1; "p$RestartWho stopped at $([int]$el) s"
    }
    if ($restartState -eq 1 -and $el -ge $RestartAt + $RestartAfter) {
        $procs[$RestartWho] = Start-Instance $RestartWho $true; $prev.Remove($RestartWho); $restartState = 2
        "p$RestartWho started again at $([int]$el) s"
    }
    if (-not ($procs.Values | ? { -not $_.HasExited })) { break }
    $g = (& nvidia-smi --query-gpu=utilization.gpu,memory.used --format=csv,noheader,nounits) -split ','
    for ($i = 0; $i -lt $Count; $i++) {
        $p = $procs[$i]; if ($p.HasExited) { continue }
        $p.Refresh(); $cpu = $p.TotalProcessorTime.TotalSeconds
        $pct = 0; if ($prev[$i]) { $pct = [math]::Round(100 * ($cpu - $prev[$i].cpu) / (($now - $prev[$i].t).TotalSeconds * $cores), 1) }
        $prev[$i] = @{ cpu = $cpu; t = $now }
        "{0},{1},{2},{3},{4},{5},{6}" -f [math]::Round($el, 1), $i, $pct,
            [math]::Round($p.WorkingSet64 / 1MB), [math]::Round($p.PrivateMemorySize64 / 1MB), $g[0].Trim(), $g[1].Trim() |
            Out-File $csv -Append -Encoding utf8
    }
}
for ($i = 0; $i -lt $Count; $i++) {
    $p = $procs[$i]; $early = $p.HasExited
    if (-not $early) { Stop-Process -Id $p.Id -Force }
    "p$i exitedEarly=$early code=$($p.ExitCode)"
}
