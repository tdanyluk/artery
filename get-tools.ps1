# Fetches what a build on Windows needs into .tools, once. Each file is checked against its SHA-256. Used by build.bat.
# What is there already stays. -Only takes some of them, for tests. About 510 MB to download, 3 GB on the disk.
param([string[]]$Only)
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
Set-Location $PSScriptRoot
$Blood = 'https://github.com/anomalyco/blood/releases/download'
$Ours = 'https://github.com/tdanyluk/artery/releases/download/v0.1.4'; $Llvm = 'llvm-mingw-20261215-ucrt-x86_64'; $Ffmpeg = 'ffmpeg-N-131207-gda8c815cd5-win64-lgpl-shared'
$AwsSum = '8abe41202f62287f19b816838cccf3aa258d0e39f399bf1a2a77abac702524b3'
$Tools = @(
  @{ Name = 'b21'; Says = 'Blood 0.0.21, for the engine'; File = 'blood-0.0.21.zip'; To = '.tools\b21'; Has = 'bin\blood.exe'
    Url = "$Blood/v0.0.21/blood-0.0.21-windows-x86_64.zip"; Sum = '14a9f40f751ad9c623b910f37febeb1b6077b25432b237b0650890751e27f664' }
  @{ Name = 'b28'; Says = 'Blood 0.0.28, for the window'; File = 'blood-0.0.28.zip'; To = '.tools\b28'; Has = 'bin\blood.exe'
    Url = "$Blood/v0.0.28/blood-0.0.28-windows-x86_64.zip"; Sum = '096ab95093b94792736121437f43f5eed7a240d14030196c126db79dd1f6aa0b' }
  @{ Name = 'llvm'; Says = 'Clang and its linker'; File = 'llvm-mingw.zip'; To = '.tools\llvm'; Has = "$Llvm\bin\clang.exe"
    Url = "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/$Llvm.zip"; Sum = '3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797' }
  @{ Name = 'aws'; Says = 'AWS-LC, for encryption'; File = 'awslc.zip'; To = 'engine\pkg\awstls\vendor\windows-x64'; Has = 'licenses'
    Url = "https://anoma.ly/release/awslc/files/$AwsSum/awslc-5.19.0-1-windows-x64.zip"; Sum = $AwsSum }
  # Its makers delete builds of a single day after a while, so our release has a copy. The window works without it, but plays no video and sound.
  @{ Name = 'ffmpeg'; Says = 'FFmpeg, for video and sound'; File = 'ffmpeg.zip'; To = '.work\ffmpeg-N-131207\files'; Has = "$Ffmpeg\bin"; Optional = $true
    Url = "https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-12-30-12-43/$Ffmpeg.zip", "$Ours/$Ffmpeg.zip"; Sum = '8363d931496eb098f0199f6dd86e29726d5b1738b92cc3e43c613f15bef2e908' }
)

function Get-Studio {
  $where = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
  $ask = '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'
  # 2022 first: the one that all our builds were made with.
  $found = if (Test-Path $where) { & $where -version '[17.0,18.0)' @ask; & $where @ask }
  $vars = "$(@($found)[0])\VC\Auxiliary\Build\vcvars64.bat"
  if (!$found -or !(Test-Path $vars)) { throw "Visual Studio's C++ tools are missing. Install 'Desktop development with C++' (Visual Studio 2022 or its Build Tools, both free of charge): https://visualstudio.microsoft.com/downloads/" }
  $vars
}

# The file of one tool, in .tools\dl. A download that was cut off doesn't count, as it gets its name only at the end.
function Get-File($t) {
  $file = ".tools\dl\$($t.File)"
  if (!(Test-Path $file)) {
    "  downloading $($t.Says)" | Out-Host
    foreach ($url in $t.Url) { & "$env:SystemRoot\System32\curl.exe" -fsSL --retry 3 -o "$file.part" $url; if (!$LASTEXITCODE) { break } }
    if ($LASTEXITCODE) { throw "could not download $($t.Url -join ' or ')" }
    Move-Item "$file.part" $file
  }
  if ((Get-FileHash $file -Algorithm SHA256).Hash -ne $t.Sum) { throw "$file is not the expected file. Delete it and try again." }
  $file
}

# Into a folder beside it first, so that a stopped run leaves no half tool.
function Expand-Tool($t, $file) {
  if ($t.Name -eq 'aws') { $null = & engine\tools\vendor-awslc.ps1 $file; return }
  $new = "$($t.To).new"; if (Test-Path $new) { Remove-Item $new -Recurse -Force }
  $null = New-Item $new -ItemType Directory -Force
  & "$env:SystemRoot\System32\tar.exe" -xf $file -C $new
  if ($LASTEXITCODE) { throw "could not unpack $file" }
  Move-Item $new $t.To
}

# How the other scripts start the compilers: .tools\env.cmd 21|21f|28 command...
function Write-Env($vars) {
  $text = @'
@echo off
rem Written by get-tools.ps1. Usage: env.cmd 21^|21f^|28 command...   Runs a command with Blood, Clang, LLD and the Windows SDK set up.
set "VSCMD_SKIP_SENDTELEMETRY=1"
call "VARS" >nul
set "T=%~dp0"
set "PATH=%T%b%1\bin;%T%link;%T%llvm\LLVM\bin;%PATH%"
set "BLOOD_CC=%T%llvm\LLVM\bin\clang.exe"
%2 %3 %4 %5 %6 %7 %8 %9
'@
  [IO.File]::WriteAllText("$PSScriptRoot\.tools\env.cmd", ($text.Replace('VARS', $vars).Replace('LLVM', $Llvm) -replace '\r?\n', "`r`n") + "`r`n", [Text.Encoding]::Default)
}

# Blood asks for a linker of this name, which Clang's package calls ld.lld.
function Copy-Linker {
  if (Test-Path .tools\link\lld-link.exe) { return }
  $null = New-Item .tools\link -ItemType Directory -Force
  Copy-Item ".tools\llvm\$Llvm\bin\*.dll" .tools\link
  Copy-Item ".tools\llvm\$Llvm\bin\ld.lld.exe" .tools\link\lld-link.exe
}

$vars = Get-Studio
$null = New-Item .tools\dl, .work\build-logs, engine\out -ItemType Directory -Force
foreach ($t in $Tools | Where-Object { !$Only -or $_.Name -in $Only }) {
  if (Test-Path "$($t.To)\$($t.Has)") { continue }
  try { Expand-Tool $t (Get-File $t) } catch { if (!$t.Optional) { throw }; "  without $($t.Says): $($_.Exception.Message)" }
}
if ($Only) { exit 0 }
Copy-Linker
if (!(Test-Path .tools\env.cmd)) { Write-Env $vars }
if (!(Test-Path .tools\b21f\bin\VCRUNTIME140.dll)) { & cmd /c compiler\make.cmd; if ($LASTEXITCODE) { throw 'could not make the faster compiler (compiler\make.cmd)' } }
'The tools are ready.'
