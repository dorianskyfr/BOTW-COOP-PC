# Runs every automated test of the fork: the protocol test in its 21 modes, upstream's targeted tests and the
# Seamless tests. Needs MSYS2 (C:\msys64, Co-op\build_coop.ps1 -Setup). Prints one line per test and a summary.
$ErrorActionPreference = "Continue"
$repo = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Push-Location $repo
$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;$env:PATH"
New-Item -ItemType Directory -Force build\tests | Out-Null
$fail = 0; $pass = 0
function Invoke-Exe([string]$name, [string]$exe, [string[]]$a) {
    & "$env:SystemRoot\System32\cmd.exe" /c "`"$exe`" $($a -join ' ') > build\tests\$name.out 2>&1"
    $code = $LASTEXITCODE
    if ($code -eq 0) { $script:pass++; "PASS $name" } else { $script:fail++; "FAIL $name (exit $code)" }
}
& clang -O1 -Iruntime tests/test_coop_net.c -lws2_32 -liphlpapi -o build/tests/test_coop_net.exe
if ($LASTEXITCODE) { "FAIL build test_coop_net"; $fail++ } else {
    $modes = "", "guest", "sim", "events", "upnp", "multi", "multi-guest", "multi-world", "multi-world-guest",
             "multi-target", "multi-target-guest", "multi-handover", "multi-farhost", "multi-objects",
             "multi-objects-guest", "names", "rejoin", "startstop", "utf8", "multi-dish", "multi-dish-guest"
    foreach ($m in $modes) {
        $n = if ($m) { "net-$m" } else { "net-host" }
        $a = if ($m) { @($m) } else { @() }
        Invoke-Exe $n "build\tests\test_coop_net.exe" $a
    }
}
& clang -O2 -Iruntime tests/test_coop_netload.c -lws2_32 -liphlpapi -lpsapi -o build/tests/test_coop_netload.exe
if ($LASTEXITCODE) { "FAIL build test_coop_netload"; $fail++ } else { Invoke-Exe "netload" "build\tests\test_coop_netload.exe" @() }
$targeted = "guardian", "downed", "downed_die", "multi", "beast", "yiga_reload", "shrine_korok", "share_idempotency",
            "orbcatch", "enemy_event", "reload", "korok_dedup", "objects", "zelda", "talk"
foreach ($t in $targeted) {
    & clang -O1 -Wall -Wno-unused-function -Iruntime "tests/test_coop_$t.c" -o "build/tests/test_coop_$t.exe" 2>$null
    if ($LASTEXITCODE) { "FAIL build test_coop_$t"; $fail++; continue }
    Invoke-Exe "coop_$t" "build\tests\test_coop_$t.exe" @()
}
foreach ($t in Get-ChildItem tests -Filter "test_seamless_*.c") {
    $n = $t.BaseName
    $extra = @()
    if ($n -eq "test_seamless_trade") { $extra += "runtime/update_crypto.c" }
    if ($n -eq "test_seamless_log") { $extra += "-march=haswell", "runtime/seamless_log.c", "-lpthread" }
    if ($n -eq "test_seamless_rejoin") { $extra += "-lws2_32", "-liphlpapi" }
    & clang -O1 -Wall -Wno-unused-function -Iruntime $t.FullName @extra -o "build/tests/$n.exe"
    if ($LASTEXITCODE) { "FAIL build $n"; $fail++; continue }
    Invoke-Exe $n "build\tests\$n.exe" @()
}
& python -I tests/test_gen_steps.py
if ($LASTEXITCODE) { $fail++; "FAIL gen_steps" } else { $pass++; "PASS gen_steps" }
"summary: $pass passed, $fail failed"
Pop-Location
exit $fail
