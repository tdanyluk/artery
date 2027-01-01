# Tests "find in page", zoom and an empty page in the real window.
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
  # At once, while the page still glides there: the button stays in place.
  [W]::Click($h, 190, 320); Wait-Title 'the page hears a click while the box is open' '*clicked*' 4
  [W]::Click($h, 190, 396); Start-Sleep -Milliseconds 300; [W]::Type($h, 'abc'); Wait-Title 'a field takes the keys from the open box' '*typed abc*' 4
  [W]::Click($h, 75, 455); Wait-Title 'a link works while the box is open' 'Nothing*' 6; Start-Sleep -Milliseconds 700
  [W]::Click($h, 23, 61); Wait-Title 'so does the toolbar: back' '*wide *' 6; Start-Sleep -Milliseconds 500
  [W]::Key($h, 27); Start-Sleep -Milliseconds 400
  [Keys2]::Ctrl($h, 0x6B)
  Wait-Title 'Ctrl and + makes the page larger' '*wide 1091*' 6
  [W]::Shot($h, "$Shots\zoom.png")
  [Keys2]::Ctrl($h, 0x30)
  Wait-Title 'Ctrl and 0 brings it back' '*wide 1200*' 6
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force; $app.WaitForExit() }
  Start-App "http://127.0.0.1:$Port/empty"
  Wait-Title 'an empty page opens' 'Nothing*' 12; Start-Sleep 1
  $c = [W]::Color($h, 600, 400); if ($c -eq '255,255,255') { 'PASS and is white' } else { $script:fails++; "FAIL an empty page is $c" }
  [W]::Click($h, 600, 400); Wait-Title 'and hears a click' 'Heard it*' 4
  "$script:fails failed"
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; if (!$site.HasExited) { Stop-Process -Id $site.Id -Force } }
