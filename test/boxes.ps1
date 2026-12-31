# Tests the scrollbars of boxes inside a page, in the real window: dragging them, and that the page hears none of it.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8804)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
$DOWN = 0x201; $UP = 0x202; $MOVE = 0x200; $TOP = 84
function Mouse($m, $x, $y) { [W]::Mouse($h, $m, $x, $TOP + $y); Start-Sleep -Milliseconds 40 }
function Drag($x0, $y0, $x1, $y1) {
  Mouse $DOWN $x0 $y0
  foreach ($k in 1..8) { Mouse $MOVE ($x0 + ($x1 - $x0) * $k / 8) ($y0 + ($y1 - $y0) * $k / 8) }
  Mouse $UP $x1 $y1
}
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/boxes"
  Wait-Title 'the page opens' '0 0 0*' 12
  Start-Sleep 2; [W]::Shot($h, "$Shots\boxes-rest.png")
  Drag 436 30 436 115
  Wait-Title 'dragging the bar of a list scrolls it' '[4-6]? 0 0*'
  Drag 60 326 440 326
  Wait-Title 'and the bar below a wide box, to its end' '[4-6]? 100 0*'
  Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\boxes-dragged.png")
  Drag 796 30 796 115
  Wait-Title 'a box that hides its bar gets the mouse itself' '[4-6]? 100 1*'
  [W]::Wheel($h, 200, ($TOP + 100), -240)
  Wait-Title 'the wheel still scrolls the list' '[5-9]? 100 1*'
  "$script:fails failed"
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; if (!$site.HasExited) { Stop-Process -Id $site.Id -Force } }
