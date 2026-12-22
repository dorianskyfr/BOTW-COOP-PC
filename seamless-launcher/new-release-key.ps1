# Creates the project's update signing key (ECDSA P-256), once. The private key goes OUTSIDE the repository: keep a
# copy in a safe place, never publish it. Without it, launchers already installed will refuse every new release.
param([Parameter(Mandatory)][string]$KeyFile)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $KeyFile) { throw "There is already a key at $KeyFile. Not replaced." }
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if ([IO.Path]::GetFullPath($KeyFile).StartsWith($repo, 'OrdinalIgnoreCase')) { throw 'Put the private key outside the repository.' }
$ec = [Security.Cryptography.ECDsa]::Create([Security.Cryptography.ECCurve]::CreateFromFriendlyName('nistP256'))
$p = $ec.ExportParameters($true)
New-Item -ItemType Directory -Force (Split-Path $KeyFile) | Out-Null
$text = "x=$([Convert]::ToBase64String($p.Q.X))`ny=$([Convert]::ToBase64String($p.Q.Y))`nd=$([Convert]::ToBase64String($p.D))`n"
[IO.File]::WriteAllText($KeyFile, $text)
$public = [Convert]::ToBase64String([byte[]]($p.Q.X + $p.Q.Y))
$cs = "namespace SeamlessLauncher;`n`n/// <summary>Public half of the update signing key (new-release-key.ps1).</summary>`nstatic class ReleaseKey`n{`n    public const string Public = `"$public`";`n}`n"
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'src\Core\ReleaseKey.cs'), $cs)
"private key: $KeyFile"
"public key written to src\Core\ReleaseKey.cs"
