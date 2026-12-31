# Tests "find in page" and zoom in the real window.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8806)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/find"
  Wait-Title 'the page opens' 'at 0 *' 12
  Start-Sleep 1
  [Keys2]::Ctrl($h, 0x46); Start-Sleep -Milliseconds 600; [W]::Shot($h, "$Shots\find-box.png")
  [W]::Type($h, 'needle'); Start-Sleep -Milliseconds 300; [W]::Key($h, 13)
  Wait-Title 'Enter finds the first place and scrolls there' 'at [1-9]* needle 1*' 6
  [W]::Shot($h, "$Shots\find.png")
  [W]::Key($h, 13)
  Wait-Title 'Enter again finds the next one' 'at [1-9]* needle 2*' 6
  [W]::Key($h, 27); Start-Sleep -Milliseconds 400
  [Keys2]::Ctrl($h, 0x6B)
  Wait-Title 'Ctrl and + makes the page larger' '*wide 1091*' 6
  [W]::Shot($h, "$Shots\zoom.png")
  [Keys2]::Ctrl($h, 0x30)
  Wait-Title 'Ctrl and 0 brings it back' '*wide 1200*' 6
  "$script:fails failed"
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; if (!$site.HasExited) { Stop-Process -Id $site.Id -Force } }
