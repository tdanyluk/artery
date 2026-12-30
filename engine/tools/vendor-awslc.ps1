# Puts AWS-LC's headers and static libraries where pkg/awstls builds against them. It downloads nothing:
# get the archive that `Source` below names yourself. A file with another SHA-256 is refused.
# usage: powershell -File tools\vendor-awslc.ps1 path\to\awslc-5.19.0-1-windows-x64.zip
param([Parameter(Mandatory)][string]$Zip)
$ErrorActionPreference = 'Stop'
$Sha = '8abe41202f62287f19b816838cccf3aa258d0e39f399bf1a2a77abac702524b3'
$Source = "https://anoma.ly/release/awslc/files/$Sha/awslc-5.19.0-1-windows-x64.zip"
$got = (Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash
if ($got -ne $Sha) { throw "Not the archive of ${Source}: its SHA-256 is $got" }
$to = Join-Path $PSScriptRoot '..\pkg\awstls\vendor\windows-x64'
$tmp = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid())
try {
  Add-Type -AssemblyName System.IO.Compression.FileSystem
  [IO.Compression.ZipFile]::ExtractToDirectory((Resolve-Path -LiteralPath $Zip).Path, $tmp)
  $from = Join-Path $tmp 'awslc-5.19.0-1-windows-x64'
  if (Test-Path -LiteralPath $to) { throw "$to is already there; remove it first" }
  $null = New-Item -ItemType Directory -Path $to
  foreach ($d in 'include', 'lib', 'licenses') { Copy-Item -LiteralPath (Join-Path $from $d) -Destination $to -Recurse }
  "AWS-LC 5.19.0 is in $((Resolve-Path -LiteralPath $to).Path)"
} finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force } }
