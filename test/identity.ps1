# Changes the browser identifier and the homepage in the real window's settings, and looks at what a page is told.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8797)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0; $os = if ($env:ARTERY_LINUX) { 'Linux x86_64' } else { 'Win32' }
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\identity.py`"", $Port -PassThru -WindowStyle Hidden

function Open-Settings { [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 300 }
function Test-Home($what, $want) {
  for ($i = 0; $i -lt 40; $i++) { $got = (Get-Content $settings -Raw -ErrorAction SilentlyContinue | ConvertFrom-Json).home; if ($got -eq $want) { "PASS $what"; return }; Start-Sleep -Milliseconds 50 }
  $script:fails++; "FAIL ${what}: the homepage is '$got'"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "$base/"; Wait-Title 'at first it is Artery, on this system' "Chrome/* same $os*artery no hints*" 20; Start-Sleep -Milliseconds 400
  Open-Settings; [W]::Shot($h, "$Shots\identity.png")
  [W]::Click($h, 705, 132); Test-Home '"Use this page" sets the homepage' "$base/"
  [W]::Click($h, 430, 132); Start-Sleep -Milliseconds 150; [W]::Key($h, 35); [W]::Type($h, 'two'); Start-Sleep -Milliseconds 100; [W]::Key($h, 13); Test-Home 'typing and Enter' "$base/two"
  [W]::Click($h, 465, 632); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\identity-chrome.png")
  Open-Settings; [W]::Click($h, 101, 61); Wait-Title 'then it is Chrome, on the same system' "Chrome/* same $os*plain hints*"
  [W]::Click($h, 101, 61); Start-Sleep -Milliseconds 300; [W]::Click($h, 141, 61); Wait-Title 'the homepage is told the same' "Chrome/* same $os*plain hints*"
  Open-Settings; [W]::Click($h, 350, 632); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\identity-engine.png"); Open-Settings; [W]::Click($h, 101, 61); Wait-Title 'then Blood Browser alone' "Chrome/* same $os*engine no hints*"
  Open-Settings; [W]::Click($h, 555, 632); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\identity-firefox.png"); Open-Settings; [W]::Click($h, 101, 61); Wait-Title 'then Firefox, without hints' "Firefox/* same $os*plain bare*"
  Open-Settings; [W]::Click($h, 250, 632); Start-Sleep -Milliseconds 300; Open-Settings; [W]::Click($h, 101, 61); Wait-Title 'and Artery again' "Chrome/* same $os*artery no hints*"
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
