# Runs every automated test of the fork: the protocol test in its 21 modes, upstream's targeted tests and the
# Seamless tests. Needs MSYS2 (C:\msys64, Co-op\build_coop.ps1 -Setup). Prints one line per test and a summary.
# The parts do not depend on each other (each net test takes a free port) and run at the same time; -Only <part>: one.
param([ValidateSet("", "net1", "net2", "net3", "load1", "load2", "load3", "load4", "upstream", "seamless1", "seamless2", "seamless3", "seamless4", "seamless5")][string]$Only = "")
$ErrorActionPreference = "Continue"
$repo = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Push-Location $repo
$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;$env:PATH"
New-Item -ItemType Directory -Force build\tests | Out-Null
$fail = 0; $pass = 0
if (-not $Only) {
    $parts = foreach ($p in "net1", "net2", "net3", "load1", "load2", "load3", "load4", "upstream", "seamless1", "seamless2", "seamless3", "seamless4", "seamless5") {
        $o = "build\tests\part-$p.txt"
        $run = Start-Process powershell -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Only $p" `
            -PassThru -WindowStyle Hidden -RedirectStandardOutput $o -RedirectStandardError "$o.err"
        $null = $run.Handle  # (or its exit code is lost)
        @{ Name = $p; Out = $o; Run = $run }
    }
    foreach ($p in $parts) {
        $p.Run.WaitForExit()
        $lines = @(Get-Content $p.Out)
        $lines | Where-Object { $_ -notmatch "^summary:" }
        if ("$($lines | Select-Object -Last 1)" -match "^summary: (\d+) passed, (\d+) failed" -and $p.Run.ExitCode -eq [int]$Matches[2]) {
            $pass += [int]$Matches[1]; $fail += [int]$Matches[2]
        } else { $fail++; "FAIL part $($p.Name) did not end (exit $($p.Run.ExitCode))" }
    }
    "summary: $pass passed, $fail failed"
    Pop-Location
    exit $fail
}
function Invoke-Exe([string]$name, [string]$exe, [string[]]$a) {
    & "$env:SystemRoot\System32\cmd.exe" /c "`"$exe`" $($a -join ' ') > build\tests\$name.out 2>&1"
    $code = $LASTEXITCODE
    if ($code -eq 0) { $script:pass++; "PASS $name" } else { $script:fail++; "FAIL $name (exit $code)" }
}
if ($Only -like "net*") {
$part = [int]$Only.Substring(3) - 1
$net = "test_coop_$Only.exe"
& clang -O1 -Iruntime tests/test_coop_net.c -lws2_32 -liphlpapi -o "build/tests/$net"
if ($LASTEXITCODE) { "FAIL build test_coop_net"; $fail++ } else {
    $modes = "", "guest", "sim", "events", "upnp", "multi", "multi-guest", "multi-world", "multi-world-guest",
             "multi-target", "multi-target-guest", "multi-handover", "multi-farhost", "multi-objects",
             "multi-objects-guest", "names", "rejoin", "startstop", "utf8", "multi-dish", "multi-dish-guest"
    for ($i = $part; $i -lt $modes.Count; $i += 3) {
        $m = $modes[$i]
        $n = if ($m) { "net-$m" } else { "net-host" }
        $a = if ($m) { @($m) } else { @() }
        Invoke-Exe $n "build\tests\$net" $a
    }
}
}
if ($Only -like "load*") {
$n = $Only.Substring(4)
& clang -O2 -Iruntime tests/test_coop_netload.c -lws2_32 -liphlpapi -lpsapi -o "build/tests/test_coop_net$Only.exe"
if ($LASTEXITCODE) { "FAIL build test_coop_netload"; $fail++ } else { Invoke-Exe "netload-$n" "build\tests\test_coop_net$Only.exe" @($n) }
}
if ($Only -eq "upstream") {
$targeted = "guardian", "downed", "downed_die", "multi", "beast", "yiga_reload", "shrine_korok", "share_idempotency",
            "orbcatch", "enemy_event", "reload", "korok_dedup", "objects", "zelda", "talk"
foreach ($t in $targeted) {
    & clang -O1 -Wall -Wno-unused-function -Iruntime "tests/test_coop_$t.c" -o "build/tests/test_coop_$t.exe" 2>$null
    if ($LASTEXITCODE) { "FAIL build test_coop_$t"; $fail++; continue }
    Invoke-Exe "coop_$t" "build\tests\test_coop_$t.exe" @()
}
}
if ($Only -like "seamless*") {
$part = [int]$Only.Substring(8) - 1
$all = @(Get-ChildItem tests -Filter "test_seamless_*.c" | Sort-Object Name)
for ($i = $part; $i -lt $all.Count; $i += 5) {
    $t = $all[$i]
    $n = $t.BaseName
    $extra = @()
    if ($n -eq "test_seamless_trade") { $extra += "runtime/update_crypto.c" }
    if ($n -eq "test_seamless_log") { $extra += "-march=haswell", "runtime/seamless_log.c", "-lpthread" }
    if ($n -in "test_seamless_rejoin", "test_seamless_onepouch") { $extra += "-lws2_32", "-liphlpapi" }
    & clang -O1 -Wall -Wno-unused-function -Iruntime $t.FullName @extra -o "build/tests/$n.exe"
    if ($LASTEXITCODE) { "FAIL build $n"; $fail++; continue }
    Invoke-Exe $n "build\tests\$n.exe" @()
}
if ($part -eq 0) {
    & python -I tests/test_gen_steps.py
    if ($LASTEXITCODE) { $fail++; "FAIL gen_steps" } else { $pass++; "PASS gen_steps" }
}
}
"summary: $pass passed, $fail failed"
Pop-Location
exit $fail
