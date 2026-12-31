# Builds BOTW-Seamless-Coop.exe, its installer, the portable ZIP, the signed release manifest and the SHA-256 list.
# Needs only Windows and an internet connection the first time (the C# compiler and the .NET Framework 4.8 reference
# files come from nuget.org, pinned by version and SHA-256). Nothing is published.
#
#   powershell -File seamless-launcher\build.ps1                 the launcher alone
#   powershell -File seamless-launcher\build.ps1 -Package        everything (after Co-op\build_coop.sh)
#   ... -KeyFile <private key>                                   signs release.json (new-release-key.ps1)
#   ... -Rendezvous host:port                                 the rendezvous server announced in the signed manifest
#   ... -ReportsUrl https://...                              the diagnostic-report server in the signed manifest (empty: none)
#   ... -Test                                                    also builds and runs the launcher's tests
param([switch]$Package, [switch]$Test, [string[]]$TestGroups = @('coeur', 'aventures', 'reseau'), [string]$KeyFile = '', [string]$Rendezvous = '', [string]$ReportsUrl = '', [string]$ReportsKey = '', [string]$TestPublicKey = '', [string]$Break = '', [string]$Version = '', [string]$Out = '', [string]$ModDir = '')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$here = $PSScriptRoot
$repo = (Resolve-Path (Join-Path $here '..')).Path
if (!$Version) { $Version = [IO.File]::ReadAllText((Join-Path $here 'VERSION')).Trim() }
if ($KeyFile -and $Rendezvous -notmatch '^[A-Za-z0-9.-]{3,120}:[0-9]{2,5}$') { throw 'a signed release needs -Rendezvous host:port: without it nobody can join by code (rc.4.2)' }
if ($Version -notmatch '^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$') { throw "bad version: $Version" }
if (!$Out) { $Out = Join-Path $repo 'build\launcher-dist' }
if (!$ModDir) { $ModDir = Join-Path $repo 'build\coop-dist\Co-op' }
$tools = Join-Path $repo 'build\launcher-tools'
$obj = Join-Path $repo 'build\launcher-obj'
New-Item -ItemType Directory -Force $tools, $obj, $Out | Out-Null

# ---- compiler and reference files
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
foreach ($p in @(
        @('microsoft.net.compilers.toolset', '4.14.0', '941A9CF3EA618D88D01A3DD6B1A45A06BCF07716A9F81CE4031CAA3EDD24A845'),
        @('microsoft.netframework.referenceassemblies.net48', '1.0.3', '8A7E348538E7EB91351696911689F49E3D4F63F8BAB517432BBE159B8B1104A2'))) {
    $zip = Join-Path $tools "$($p[0]).$($p[1]).zip"
    $dir = Join-Path $tools $p[0]
    if (!(Test-Path $zip)) {
        "downloading $($p[0]) $($p[1])"
        Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/$($p[0])/$($p[1])/$($p[0]).$($p[1]).nupkg" -OutFile "$zip.part" -UseBasicParsing
        Move-Item "$zip.part" $zip
    }
    if ((Get-FileHash $zip).Hash -ne $p[2]) { Remove-Item $zip; throw "$($p[0]): wrong SHA-256, file removed" }
    if (!(Test-Path (Join-Path $dir 'build')) -and !(Test-Path (Join-Path $dir 'tasks'))) { Expand-Archive $zip $dir -Force }
}
$csc = Join-Path $tools 'microsoft.net.compilers.toolset\tasks\net472\csc.exe'
$ref = Join-Path $tools 'microsoft.netframework.referenceassemblies.net48\build\.NETFramework\v4.8'

# ---- compile
$numbers = ($Version -split '-')[0] + '.0'
$info = Join-Path $obj 'Version.cs'
[IO.File]::WriteAllText($info, @"
[assembly: System.Reflection.AssemblyTitle("BOTW Seamless Coop")]
[assembly: System.Reflection.AssemblyProduct("BOTW Seamless Coop")]
[assembly: System.Reflection.AssemblyCopyright("Copyright (c) 2026 dorianskyfr, MIT License")]
[assembly: System.Reflection.AssemblyVersion("$numbers")]
[assembly: System.Reflection.AssemblyFileVersion("$numbers")]
[assembly: System.Reflection.AssemblyInformationalVersion("$Version")]
[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8", FrameworkDisplayName = ".NET Framework 4.8")]
"@)
$icon = Join-Path $here 'icon.ico'
function Invoke-Csc([string]$Target, [string]$Exe, [string[]]$Sources, [string[]]$Extra) {
    if ($Break) { $Extra += "/define:$Break" }   # (tests\update-e2e.ps1: a launcher that does not open)
    $a = @('/nologo', "/target:$Target", "/resource:$here\src\en.txt,en.txt", '/platform:x64', '/langversion:12', '/optimize+', '/deterministic+', '/debug-', '/unsafe+', '/nostdlib+', '/nowarn:1701,1702',
        '/nullable:disable', '/utf8output', '/warnaserror+', "/pathmap:$repo=.", "/win32manifest:$here\app.manifest", "/out:$Exe")
    if (Test-Path $icon) { $a += "/win32icon:$icon" }
    foreach ($r in 'mscorlib', 'System', 'System.Core', 'System.Drawing', 'System.Windows.Forms', 'System.Net.Http', 'System.IO.Compression',
        'System.IO.Compression.FileSystem', 'System.Security', 'System.Management', 'Microsoft.CSharp') { $a += "/reference:$ref\$r.dll" }
    $rsp = Join-Path $obj ([IO.Path]::GetFileNameWithoutExtension($Exe) + '.rsp')
    [IO.File]::WriteAllLines($rsp, [string[]](($a + $Extra + $Sources + $info) | ForEach-Object { if ($_ -match '^(/[a-z0-9]+[:+])(.*)$' -and $_ -match ' ') { "$($Matches[1])`"$($Matches[2])`"" } elseif ($_ -match ' ') { "`"$_`"" } else { $_ } }))
    & $csc '/noconfig' "@$rsp"
    if ($LASTEXITCODE) { throw "compiling $([IO.Path]::GetFileName($Exe)) failed" }
}
$core = (Get-ChildItem (Join-Path $here 'src\Core') -Filter *.cs | Sort-Object Name).FullName
if ($TestPublicKey) {   # (tests\update-e2e.ps1: launchers that trust a throw-away key; never for a release)
    if ($KeyFile) { throw '-TestPublicKey and -KeyFile exclude each other' }
    $testKey = Join-Path $obj 'ReleaseKey.cs'
    [IO.File]::WriteAllText($testKey, "namespace SeamlessLauncher { static class ReleaseKey { public const string Public = `"$TestPublicKey`"; } }")
    $core = @($core | Where-Object { $_ -notlike '*\ReleaseKey.cs' }) + $testKey
}
$ui = (Get-ChildItem (Join-Path $here 'src\Ui') -Filter *.cs | Sort-Object Name).FullName
$exe = Join-Path $Out 'BOTW-Seamless-Coop.exe'
Invoke-Csc 'winexe' $exe ($core + $ui + (Join-Path $here 'src\Program.cs')) @()
"launcher: $exe ($((Get-Item $exe).Length) bytes)"

if ($Test) {
    $t = Join-Path $obj 'launcher-tests.exe'
    Invoke-Csc 'exe' $t ($core + $ui + (Join-Path $here 'src\Program.cs') + (Get-ChildItem (Join-Path $here 'tests') -Filter *.cs | Sort-Object Name).FullName) @('/main:SeamlessLauncher.Tests')
    $env:SEAMLESS_SOURCE = $here   # (the tests read the sources to find French texts that have no English)
    $runs = foreach ($g in $TestGroups) {
        $o = Join-Path $obj "tests-$g.txt"
        [pscustomobject]@{ Out = $o; P = Start-Process $t $g -NoNewWindow -PassThru -RedirectStandardOutput $o -RedirectStandardError "$o.err" }
    }
    $bad = 0
    foreach ($r in $runs) { $null = $r.P.Handle; $r.P.WaitForExit(); [IO.File]::ReadAllText($r.Out); [IO.File]::ReadAllText("$($r.Out).err"); if ($r.P.ExitCode) { $bad++ } }
    if ($bad) { throw 'launcher tests failed' }
}
if (!$Package) { return }

# ---- packages
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$stamp = [DateTimeOffset]::new(2026, 1, 1, 0, 0, 0, [TimeSpan]::Zero)   # (fixed: the same files give the same archive)
function New-Zip([string]$Path, [object[]]$Items) {   # items: @(file, name in the archive)
    if (Test-Path $Path) { Remove-Item $Path }
    $z = [IO.Compression.ZipFile]::Open($Path, 'Create')
    try {
        foreach ($i in $Items | Sort-Object { $_[1] }) {
            $e = $z.CreateEntry($i[1], 'Optimal')
            $e.LastWriteTime = $stamp
            $to = $e.Open(); $from = [IO.File]::OpenRead($i[0])
            try { $from.CopyTo($to) } finally { $from.Dispose(); $to.Dispose() }
        }
    } finally { $z.Dispose() }
}
$manifest = Join-Path $ModDir 'manifest.json'
if (!(Test-Path $manifest)) { throw "No mod build in $ModDir. Run Co-op\build_coop.sh first." }
$coop = [IO.File]::ReadAllText($manifest) | ConvertFrom-Json
$modName = "BOTW-Seamless-Coop-mod-$Version.zip"
$modZip = Join-Path $Out $modName
"packing $modName"
New-Zip $modZip @(Get-ChildItem $ModDir -Recurse -File | Where-Object { $_.FullName -notmatch '\\(__pycache__|local|play[^\\]*)\\' } |
        ForEach-Object { , @($_.FullName, ('Co-op/' + $_.FullName.Substring($ModDir.Length + 1).Replace('\', '/'))) })
function Get-Asset([string]$File) { [ordered]@{ name = [IO.Path]::GetFileName($File); size = (Get-Item $File).Length; sha256 = (Get-FileHash $File).Hash.ToLowerInvariant() } }
$ids = @('gamelib.id', 'gamelib-compat.id' | ForEach-Object { [IO.File]::ReadAllText((Join-Path $ModDir $_)).Trim() })
$release = [ordered]@{
    schema = 1; version = $Version; channel = $(if ($Version -match '-dev') { 'dev' } elseif ($Version -match '-') { 'beta' } else { 'stable' })
    published = (Get-Date -Format 'yyyy-MM-dd'); protocol = [int]$coop.protocol; coop_version = $coop.version; gamelib = $ids; rendezvous = $Rendezvous; reports = $ReportsUrl; reports_key = $ReportsKey
    notes = [IO.File]::ReadAllText((Join-Path $here 'NOTES.md')).Trim(); mod = Get-Asset $modZip; launcher = Get-Asset $exe
}
$json = Join-Path $Out 'release.json'
$text = ($release | ConvertTo-Json -Depth 5).Replace("`r`n", "`n")
[IO.File]::WriteAllText($json, $text, [Text.UTF8Encoding]::new($false))
$sig = "$json.sig"
if (Test-Path $sig) { Remove-Item $sig }
if ($KeyFile) {
    $k = @{}
    foreach ($l in [IO.File]::ReadAllLines($KeyFile)) { if ($l -match '^([xyd])=(.+)$') { $k[$Matches[1]] = [Convert]::FromBase64String($Matches[2]) } }
    $p = New-Object Security.Cryptography.ECParameters
    $p.Curve = [Security.Cryptography.ECCurve]::CreateFromFriendlyName('nistP256')
    $q = New-Object Security.Cryptography.ECPoint
    $q.X = $k.x; $q.Y = $k.y; $p.Q = $q; $p.D = $k.d
    $ec = [Security.Cryptography.ECDsa]::Create($p)
    $s = $ec.SignData([Text.Encoding]::UTF8.GetBytes($text), [Security.Cryptography.HashAlgorithmName]::SHA256)
    [IO.File]::WriteAllText($sig, [Convert]::ToBase64String($s))
    'release.json signed'
} else { 'release.json NOT signed (no -KeyFile): good for local use, refused by the updater' }

$files = @(
    , @($exe, 'BOTW-Seamless-Coop.exe')
    , @($modZip, "mod/$modName")
    , @($json, 'mod/release.json')
    , @((Join-Path $here 'LISEZMOI.txt'), 'LISEZMOI.txt')
    , @((Join-Path $here 'LICENSE.txt'), 'LICENSE.txt')
)
if (Test-Path $sig) { $files += , @($sig, 'mod/release.json.sig') }
$payload = Join-Path $obj 'payload.zip'
New-Zip $payload $files
$marker = Join-Path $obj 'portable.txt'
[IO.File]::WriteAllText($marker, "Mode portable : le lanceur garde ses donnees dans le dossier « data » a cote de lui. Supprimez ce fichier pour utiliser AppData.`r`n", [Text.UTF8Encoding]::new($false))
$portable = Join-Path $Out "BOTW-Seamless-Coop-Portable.zip"
New-Zip $portable (@($files | ForEach-Object { , @($_[0], "BOTW-Seamless-Coop/$($_[1])") }) + , @($marker, 'BOTW-Seamless-Coop/portable.txt'))
$setup = Join-Path $Out 'BOTW-Seamless-Coop-Setup.exe'
Invoke-Csc 'winexe' $setup @((Join-Path $here 'src\Setup\SetupProgram.cs'), (Join-Path $here 'src\Core\Lang.cs'), (Join-Path $here 'src\Ui\Ui.cs'), (Join-Path $here 'src\Ui\Logo.cs')) @("/resource:$payload,payload.zip", '/nowarn:0649')

$sums = foreach ($f in $exe, $setup, $portable, $modZip, $json, $sig) { if (Test-Path $f) { (Get-FileHash $f).Hash.ToLowerInvariant() + '  ' + [IO.Path]::GetFileName($f) } }
[IO.File]::WriteAllText((Join-Path $Out 'SHA256SUMS.txt'), ($sums -join "`n") + "`n")
$sums
