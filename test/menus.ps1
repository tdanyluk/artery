# Tests the right-click menus and the task manager in the real window, with posted messages.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8799)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
$panel = '32,36,44'

# Whether a menu covers the point: its ground has a colour of its own.
function Test-Menu($what, $x, $y, $open) {
  for ($i = 0; $i -lt 30; $i++) { $c = [W]::Color($h, $x, $y); if (($c -eq $panel) -eq $open) { "PASS $what"; return }; Start-Sleep -Milliseconds 50 }
  $script:fails++; "FAIL ${what}: the colour is $c"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "$base/links"
  Wait-Title 'start page' 'Links*' 20; Start-Sleep -Milliseconds 500
  # The menu opens where the click was: its first line is 21 points lower, the next ones 30 apart.
  [W]::RightClick($h, 150, 166); Test-Menu 'right-clicking a link opens a menu' 370 187 $true; [W]::Shot($h, "$Shots\menus-link.png")
  [W]::Key($h, 27); Test-Menu 'Escape closes it' 370 187 $false
  [W]::RightClick($h, 150, 166); Test-Menu 'it opens again' 370 187 $true
  [W]::Click($h, 200, 187); Wait-Title 'the link opens in a new tab' 'Page two*'; Start-Sleep -Milliseconds 400
  [W]::RightClick($h, 300, 20); Test-Menu 'right-clicking a tab opens a menu' 440 57 $true; [W]::Shot($h, "$Shots\menus-tab.png")
  [W]::Key($h, 27); Start-Sleep -Milliseconds 200

  [W]::TitleMenu($h, 0); Start-Sleep -Milliseconds 3500; [W]::Shot($h, "$Shots\menus-tasks.png")
  [W]::Click($h, 200, 190); Wait-Title 'a line of the task manager shows its tab' 'Links*'; Start-Sleep -Milliseconds 400
  [W]::RightClick($h, 100, 20); Test-Menu 'the menu of the first tab' 240 57 $true
  [W]::Click($h, 100, 87); Start-Sleep -Milliseconds 500
  [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\menus-settings.png"); [W]::Click($h, 1177, 61)

  [W]::Click($h, 600, 61); Start-Sleep -Milliseconds 200; [W]::Type($h, "$base/own"); [W]::Key($h, 13)
  Wait-Title 'a page with a menu of its own' 'Mine*'; Start-Sleep -Milliseconds 400
  [W]::RightClick($h, 400, 300); Wait-Title 'gets the click' 'Own menu*'; Start-Sleep -Milliseconds 500
  Test-Menu 'and ours stays closed' 620 321 $false
  [W]::Click($h, 600, 61); Start-Sleep -Milliseconds 200; [W]::Type($h, "$base/player"); [W]::Key($h, 13)
  Wait-Title 'a player that keeps the click to itself' 'Player*'; Start-Sleep -Milliseconds 400
  [W]::RightClick($h, 400, 300); Wait-Title 'gets it' 'Video menu*'; Start-Sleep -Milliseconds 500
  Test-Menu 'and ours stays closed there too' 620 321 $false
  [W]::Click($h, 201, 22)
  if ($app.WaitForExit(4000)) { 'PASS only one tab was left' } else { $script:fails++; 'FAIL the other tab is still there' }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
