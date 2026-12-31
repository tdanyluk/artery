# Changes the browser identifier and the homepage in the real window's settings, and looks at what a page is told.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8797)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\identity.py`"", $Port -PassThru -WindowStyle Hidden

function Open-Settings { [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 300 }
function Test-Home($what, $want) {
  for ($i = 0; $i -lt 40; $i++) { $got = (Get-Content $settings -Raw -ErrorAction SilentlyContinue | ConvertFrom-Json).home; if ($got -eq $want) { "PASS $what"; return }; Start-Sleep -Milliseconds 50 }
  $script:fails++; "FAIL ${what}: the homepage is '$got'"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "$base/"; Wait-Title 'at first it is the engine' 'Chrome/* same Linux*no hints*' 20; Start-Sleep -Milliseconds 400
  Open-Settings; [W]::Shot($h, "$Shots\identity.png")
  [W]::Click($h, 705, 132); Test-Home '"Use this page" sets the homepage' "$base/"
  [W]::Click($h, 430, 132); Start-Sleep -Milliseconds 150; [W]::Key($h, 35); [W]::Type($h, 'two'); Start-Sleep -Milliseconds 100; [W]::Key($h, 13); Test-Home 'typing and Enter' "$base/two"
  # Only a PC with Chrome offers its identifier; the Ubuntu of the tests has none.
  if (!$env:ARTERY_LINUX) {
  [W]::Click($h, 391, 532); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\identity-chrome.png")
  Open-Settings; [W]::Click($h, 101, 61); Wait-Title 'then it is Chrome' 'Chrome/* same Win32 hints*'
  [W]::Click($h, 101, 61); Start-Sleep -Milliseconds 300; [W]::Click($h, 141, 61); Wait-Title 'the homepage is told the same' 'Chrome/* same Win32 hints*'
  Open-Settings; [W]::Click($h, 275, 532); Start-Sleep -Milliseconds 300; Open-Settings; [W]::Click($h, 101, 61); Wait-Title 'and the engine again' 'Chrome/* same Linux*no hints*'
  }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
