# Real self-update of the launcher, on this PC, with real windows and a local feed: from one version to the next, then
# with a version that does not open, one that hangs, a damaged file, a manifest signed by someone else, a game running
# and a helper that dies. Uses a throw-away key: these launchers accept nothing from the project, and the reverse.
# Needs Python for the local web server. About three minutes.
param([string]$Work = (Join-Path $env:TEMP 'botw seamless essai maj é'))
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$build = Join-Path $here '..\build.ps1'
if (Test-Path $Work) { Remove-Item $Work -Recurse -Force }
$feed = Join-Path $Work 'feed'
$app = Join-Path $Work 'Mon lanceur à moi'
$data = Join-Path $Work 'données'
New-Item -ItemType Directory -Force $feed, $app, $data | Out-Null
$port = Get-Random -Minimum 20000 -Maximum 40000
$url = "http://127.0.0.1:$port"
$script:bad = 0
function Check([string]$What, [bool]$Ok) { if ($Ok) { "  ok    $What" } else { "  ECHEC $What"; $script:bad++ } }

$ec = [Security.Cryptography.ECDsa]::Create([Security.Cryptography.ECCurve]::CreateFromFriendlyName('nistP256'))
$k = $ec.ExportParameters($true)
$public = [Convert]::ToBase64String([byte[]]($k.Q.X + $k.Q.Y))

function New-Launcher([string]$Version, [string]$Break) {
    $o = Join-Path $env:TEMP "seamless-maj-$Version"   # (the compiler's response file wants plain names)
    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $build, '-Version', $Version, '-Out', $o, '-TestPublicKey', $public)
    if ($Break) { $a += '-Break', $Break }
    & powershell @a | Out-Null
    if ($LASTEXITCODE) { throw "build $Version" }
    Join-Path $o 'BOTW-Seamless-Coop.exe'
}
function Publish([string]$Version, [string]$Exe, [switch]$Damaged, [switch]$Forged) {
    $d = Join-Path $feed "download\$Version"
    New-Item -ItemType Directory -Force $d | Out-Null
    Copy-Item $Exe $d
    $mod = Join-Path $d "mod-$Version.zip"
    [IO.File]::WriteAllText($mod, "mod $Version")
    $asset = { param($f) '{"name":"' + [IO.Path]::GetFileName($f) + '","size":' + (Get-Item $f).Length + ',"sha256":"' + (Get-FileHash $f).Hash.ToLower() + '"}' }
    $json = '{"schema":1,"version":"' + $Version + '","protocol":243,"gamelib":["aaaa"],"notes":"essai","mod":' + (& $asset $mod) + ',"launcher":' + (& $asset (Join-Path $d 'BOTW-Seamless-Coop.exe')) + '}'
    [IO.File]::WriteAllText("$d\release.json", $json)
    $by = if ($Forged) { [Security.Cryptography.ECDsa]::Create([Security.Cryptography.ECCurve]::CreateFromFriendlyName('nistP256')) } else { $ec }
    [IO.File]::WriteAllText("$d\release.json.sig", [Convert]::ToBase64String($by.SignData([Text.Encoding]::UTF8.GetBytes($json), [Security.Cryptography.HashAlgorithmName]::SHA256)))
    if ($Damaged) { $b = [IO.File]::ReadAllBytes("$d\BOTW-Seamless-Coop.exe"); $b[5000] = $b[5000] -bxor 1; [IO.File]::WriteAllBytes("$d\BOTW-Seamless-Coop.exe", $b) }
    [IO.File]::WriteAllText("$feed\releases", '[{"tag_name":"v' + $Version + '","draft":false,"prerelease":true,"assets":[{"name":"release.json"},{"name":"release.json.sig"}]}]')
    New-Item -ItemType Directory -Force "$feed\download\v$Version" | Out-Null
    Copy-Item "$d\*" "$feed\download\v$Version" -Force
}
$exe = Join-Path $app 'BOTW-Seamless-Coop.exe'
function Ask-Launcher([string]$Line) {
    $o = Join-Path $Work 'cli.txt'
    $p = Start-Process $exe "--cli $Line" -PassThru -RedirectStandardOutput $o
    $null = $p.Handle; $p.WaitForExit()   # (not -Wait: that also waits for the helper and the new launcher)
    $s = [IO.File]::Open($o, 'Open', 'Read', 'ReadWrite,Delete'); try { (New-Object IO.StreamReader $s).ReadToEnd() } finally { $s.Dispose() }
}
function Mine { @(Get-Process BOTW-Seamless-Coop, assistant -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$Work\*" }) }
function Close-All { Mine | ForEach-Object { if ($_.CloseMainWindow()) { $null = $_.WaitForExit(8000) }; if (!$_.HasExited) { $_.Kill(); $_.WaitForExit() } } }
function Version { [Diagnostics.FileVersionInfo]::GetVersionInfo($exe).ProductVersion }
# Waits for the helper to be done and a launcher window to be there.
function Settle([int]$Seconds) {
    for ($i = 0; $i -lt $Seconds * 2; $i++) {
        Start-Sleep -Milliseconds 500
        $p = Mine
        if (!($p | Where-Object Name -eq 'assistant') -and ($p | Where-Object { $_.Name -eq 'BOTW-Seamless-Coop' -and $_.MainWindowHandle -ne 0 })) { Start-Sleep 3; return $true }
    }
    return $false
}
function Tree { (Get-ChildItem $data -Recurse -File | Where-Object { $_.FullName -match 'Adventures|identite|perso' } | Sort-Object FullName | ForEach-Object { (Get-FileHash $_.FullName).Hash }) -join ',' }

$env:SEAMLESS_LAUNCHER_DATA = $data
$web = $null
try {
    'versions d''essai'
    $v1 = New-Launcher '9.0.0-beta.1'
    $v2 = New-Launcher '9.0.0-beta.2'
    $v3 = New-Launcher '9.0.0-beta.3' 'TEST_CRASH'
    $v4 = New-Launcher '9.0.0-beta.4' 'TEST_HANG'
    Copy-Item $v1 $exe
    [IO.File]::WriteAllText("$data\launcher.ini", "nickname = Éléonore`r`ncheck_updates = 0`r`n", [Text.UTF8Encoding]::new($false))
    New-Item -ItemType Directory -Force "$data\Adventures\0123456789abcdef\World\save" | Out-Null
    [IO.File]::WriteAllText("$data\Adventures\0123456789abcdef\World\save\perso.sav", 'ma partie')
    $lnk = Join-Path $Work 'raccourci.lnk'
    $s = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk); $s.TargetPath = $exe; $s.Save()
    $before = Tree
    $web = Start-Process python "-m http.server $port --bind 127.0.0.1 --directory `"$feed`"" -PassThru -WindowStyle Hidden
    Start-Sleep 2

    'refus'
    Publish '9.0.0-beta.2' $v2 -Forged
    Check 'manifeste signé par un autre : refusé' ((Ask-Launcher "update-launcher --feed $url") -match 'REFUS.*sign')
    Publish '9.0.0-beta.2' $v2 -Damaged
    Check 'fichier abîmé en route : refusé' ((Ask-Launcher "update-launcher --feed $url") -match 'REFUS.*SHA-256')
    Check 'serveur absent : expliqué' ((Ask-Launcher "update-launcher --feed http://127.0.0.1:9") -match 'REFUS.*(injoignable|répond pas)')
    Publish '9.0.0-beta.2' $v2
    $game = Join-Path $Work 'savagewind.exe'
    Copy-Item "$env:SystemRoot\System32\PING.EXE" $game
    $g = Start-Process $game '-n 60 127.0.0.1' -PassThru -WindowStyle Hidden
    Check 'jeu ouvert : refusé' ((Ask-Launcher "update-launcher --feed $url") -match 'REFUS.*jeu est ouvert')
    $g.Kill(); $g.WaitForExit()
    Check 'après ces refus, rien n''a changé' ((Version) -eq '9.0.0-beta.1' -and (Get-ChildItem $app).Count -eq 1)

    'assistant tué juste après son départ'
    $null = Ask-Launcher "update-launcher --feed $url"
    Mine | ForEach-Object { try { $_.Kill(); $_.WaitForExit() } catch { } }
    Check 'le lanceur est toujours là et entier' ((Get-FileHash $exe).Hash -in (Get-FileHash $v1).Hash, (Get-FileHash $v2).Hash)
    Copy-Item $v1 $exe -Force; Get-ChildItem $app | Where-Object Name -ne 'BOTW-Seamless-Coop.exe' | Remove-Item -Force

    'mise à jour réelle'
    Check 'assistant lancé' ((Ask-Launcher "update-launcher --feed $url") -match 'assistant lancé')
    Check 'le nouveau lanceur s''ouvre' (Settle 40)
    Check 'version 9.0.0-beta.2 en place' ((Version) -eq '9.0.0-beta.2' -and (Get-FileHash $exe).Hash -eq (Get-FileHash $v2).Hash)
    Check 'un seul fichier dans le dossier' ((Get-ChildItem $app).Count -eq 1)
    Check 'même raccourci' ((New-Object -ComObject WScript.Shell).CreateShortcut($lnk).TargetPath -eq $exe)
    Check 'aventures et réglages intacts' ((Tree) -eq $before -and [IO.File]::ReadAllText("$data\launcher.ini") -match 'Éléonore')
    Check 'restes effacés' (!(Test-Path "$data\update"))
    Close-All

    foreach ($x in @('9.0.0-beta.3', $v3, 'qui ne s''ouvre pas', 40), @('9.0.0-beta.4', $v4, 'qui se fige', 90)) {
        "version $($x[2])"
        Publish $x[0] $x[1]
        $null = Ask-Launcher "update-launcher --feed $url"
        Check 'l''ancien lanceur se rouvre' (Settle $x[3])
        Check 'l''ancienne version est revenue' ((Version) -eq '9.0.0-beta.2' -and (Get-ChildItem $app).Count -eq 1)
        Check 'aventures intactes' ((Tree) -eq $before)
        Close-All
        Check 'elle n''est plus proposée' ((Ask-Launcher "update-launcher --feed $url") -match 'lanceur à jour')
    }
}
finally {
    Close-All
    if ($web -and !$web.HasExited) { $web.Kill() }
    Remove-Item Env:SEAMLESS_LAUNCHER_DATA
}
if ($script:bad) { throw "$($script:bad) échec(s)" }
Remove-Item $Work -Recurse -Force
'tout est bon'
