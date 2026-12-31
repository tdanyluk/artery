# The questions a page asks (alert, confirm, prompt), answered with the keyboard in the real window.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8808)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
$ENTER = 13; $ESCAPE = 27
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/asks"; Wait-Title 'the page opens' 'Asks*' 12
  Start-Sleep 1; [W]::Click($h, 100, 134); Start-Sleep -Milliseconds 900; [W]::Shot($h, "$Shots\ask-prompt.png")
  [W]::Type($h, 'Blood'); Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\ask-typed.png")
  [W]::Key($h, $ENTER); Start-Sleep -Milliseconds 700; [W]::Shot($h, "$Shots\ask-confirm.png")
  [W]::Key($h, $ESCAPE); Start-Sleep -Milliseconds 700; [W]::Shot($h, "$Shots\ask-alert.png")
  [W]::Key($h, $ENTER)
  Wait-Title 'the page got both answers and goes on' 'name Blood no done*'
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
