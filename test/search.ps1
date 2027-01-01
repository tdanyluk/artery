# The question before the first search, and the switch for searching in the settings, in the real window. Nothing is sent to the search engine.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8833)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$settings = "$env:TEMP\artery-test-$Port.json"; Remove-Item $settings -ErrorAction SilentlyContinue; $env:ARTERY_SETTINGS = $settings
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\extras.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
function Shot($name) { [W]::Shot($h, "$Shots\search-$name.png") }
function Enter-Text($text) { [W]::Click($h, 900, 700); Start-Sleep -Milliseconds 150; [W]::Click($h, 300, 61); Start-Sleep -Milliseconds 250; [W]::Type($h, $text); [W]::Key($h, 13); Start-Sleep -Milliseconds 500 }
# The card's colour, where the card is and the page isn't.
function Test-Card { [W]::Color($h, 600, 135) -eq '32,36,44' }
function Get-Choice { if ((Get-Content $settings -Raw -ErrorAction SilentlyContinue) -match '"search": "(\w+)"') { $Matches[1] } else { 'none' } }
try {
  Start-Sleep -Milliseconds 700; Start-App "$base/"; Wait-Title 'the page opens' 'clean page*' 15; Start-Sleep -Milliseconds 500
  Enter-Text 'blood language'; Shot 'question'; Check 'words bring up the question' (Test-Card) (Get-Choice)
  [W]::Key($h, 27); Start-Sleep -Milliseconds 400; Check 'Escape decides nothing' (!(Test-Card) -and (Get-Choice) -eq 'none') (Get-Choice)
  Enter-Text 'blood language'; [W]::Click($h, 609, 255); Start-Sleep -Milliseconds 500; Shot 'off'; Check 'no turns search off' (!(Test-Card) -and (Get-Choice) -eq 'off') (Get-Choice)
  Enter-Text 'blood language'; $app.Refresh(); Check 'then words lead nowhere' (!(Test-Card) -and $app.MainWindowTitle -like 'clean page*') $app.MainWindowTitle
  Enter-Text "$base/short"; Wait-Title 'addresses still work' 'short*'
  [W]::Click($h, 1177, 61); Start-Sleep -Milliseconds 400; Shot 'settings'; [W]::Click($h, 227, 492); Start-Sleep -Milliseconds 500; Shot 'settings-on'; Check 'the settings turn it on' ((Get-Choice) -eq 'on') (Get-Choice)
  $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); Check 'the window closes' ($app.WaitForExit(5000)) $app.Id
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $settings -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
