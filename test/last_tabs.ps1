# Tabs that come back after a restart: only when the user wants them, in their order, and asleep until they are shown.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8810)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$folder = "$env:TEMP\artery-last-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder
$env:ARTERY_SETTINGS = "$folder\settings.json"; [IO.File]::WriteAllText("$folder\settings.json", '{"keep_tabs": true}')
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($why)" }
# Closes the window as its own X does.
function Close-App { $null = [W]::EnableWindow($h, $true); $null = $app.CloseMainWindow(); if (!$app.WaitForExit(5000)) { Stop-Process -Id $app.Id -Force; $script:fails++; 'FAIL the window closes' } }
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/two"; Wait-Title 'the first tab opens' 'Page two*' 12
  Start-Sleep 1; $null = [Keys2]::Ctrl($h, 0x54); Start-Sleep -Milliseconds 500
  [W]::Type($h, "127.0.0.1:$Port/files"); [W]::Key($h, 13); Wait-Title 'the second tab opens' 'Files*'
  Start-Sleep -Milliseconds 500; Close-App
  Start-App ''; Wait-Title 'the tab that was on screen comes back' 'Files*' 12
  Start-Sleep 1; [W]::Shot($h, "$Shots\last-tabs.png")
  [W]::Click($h, 60, 20); Wait-Title 'the other one wakes up when it is shown' 'Page two*'
  Start-Sleep -Milliseconds 500; Close-App
  [IO.File]::WriteAllText("$folder\settings.json", '{"keep_tabs": false}')
  Start-App ''; Start-Sleep 3
  Check 'nothing comes back when it is switched off' ($app.MainWindowTitle -notlike 'Page two*') $app.MainWindowTitle
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
