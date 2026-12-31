# Tests the scrollbar in the real window: dragging, clicking its track, and that the page hears none of it.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8803)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
$DOWN = 0x201; $UP = 0x202; $MOVE = 0x200
function Mouse($m, $x, $y) { [W]::Mouse($h, $m, $x, $y); Start-Sleep -Milliseconds 40 }
function Size { $r = New-Object W+R; $null = [W]::GetClientRect($h, [ref]$r); $s = [W]::GetDpiForWindow($h) / 96; @(($r.Ri / $s), ($r.B / $s)) }
try {
  Start-Sleep -Milliseconds 700
  foreach ($look in 'light', 'dark') {
    Start-App "http://127.0.0.1:$Port/bar?$look"
    Wait-Title "the $look page opens" '0 heard 0*' 12
    Start-Sleep 2
    $w, $tall = Size; $x = $w - 6; $first = 84 + 12; $last = $tall - 24 - 12
    [W]::Wheel($h, 500, 400, -120); Start-Sleep -Milliseconds 600; [W]::Shot($h, "$Shots\bar-$look-rest.png")
    [W]::Wheel($h, 500, 400, 600); Start-Sleep -Milliseconds 600
    Mouse $MOVE $x $first
    Mouse $DOWN $x $first
    foreach ($k in 1..10) { Mouse $MOVE ($x - 4 * $k) ($first + ($last - $first) * $k / 20) }
    Start-Sleep -Milliseconds 500; [W]::Shot($h, "$Shots\bar-$look-drag.png")
    Wait-Title 'dragging to the middle moves the page there' '[45]? heard 0*'
    foreach ($k in 1..10) { Mouse $MOVE $x ($first + ($last - $first) * (0.5 + $k / 20) + 20) }
    Wait-Title 'and to the end' '100 heard 0*'
    # Windows says that a mouse has left when the real one is elsewhere, so "under the mouse" is right after letting go.
    foreach ($k in 1..5) { Mouse $MOVE $x ($last - 40 * $k) }
    [W]::Mouse($h, $UP, $x, $last - 200); Start-Sleep -Milliseconds 60; [W]::Shot($h, "$Shots\bar-$look-over.png")
    Mouse $DOWN $x ($first + 40); Mouse $UP $x ($first + 40)
    Wait-Title 'a click on the track goes one screen up' '[67]? heard 0*'
    Mouse $MOVE 400 300; Mouse $DOWN 400 300; Mouse $UP 400 300
    Wait-Title 'beside the bar the page hears the click' '[67]? heard 3*'
    if ($look -eq 'light') { Stop-Process -Id $app.Id -Force; $app.WaitForExit() }
  }
  "$script:fails failed"
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; if (!$site.HasExited) { Stop-Process -Id $site.Id -Force } }
