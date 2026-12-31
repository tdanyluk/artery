# Scrolls a long page in the real window and films it: the picture may not be empty, torn or doubled, may not jump back, and has to end where the page is.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8812)
$ErrorActionPreference = 'Stop'
$MoreCode = "`n" + (Get-Content -Raw "$PSScriptRoot\scroll.cs"); . "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden

# `$coarse`: for so long there may be only the rough picture. The camera looks every 90 to 150 ms, so 200 is one look:
# at 10,000 pixels a second the engine is only just fast enough, and any other work on the PC shows.
function Test-Scroll($what, $way, [scriptblock]$do, $coarse = 0) {
  [Film]::Start($h, "$Shots\scroll-$($what -replace '\W+', '-')")
  & $do; Start-Sleep -Milliseconds 1500; [Film]::Stop()
  $app.Refresh(); $page = [double]($app.MainWindowTitle -replace '^Scroll (\d+).*', '$1'); $seen = [Film]::Report($way)
  $ok = [math]::Abs([Film]::Last - $page) -lt 6 -and $seen -match '^unclear (\d+) ms, torn 0 ms, side box twice 0 ms, elsewhere 0 ms, 0 jumps' -and [int]$Matches[1] -le $coarse
  if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) ${what}: $seen; shows $([Film]::Last), the page is at $page"
}
function Turn($times, $pause, $way) { 1..$times | ForEach-Object { [W]::Wheel($h, 600, 400, -120 * $way); Start-Sleep -Milliseconds $pause } }

try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/bands"; Wait-Title 'the page opens' 'Scroll*' 20; Start-Sleep -Milliseconds 2500
  [W]::Shot($h, "$Shots\scroll.png")
  Test-Scroll 'slowly down' 1 { Turn 25 90 1 }
  Test-Scroll 'fast down' 1 { Turn 60 10 1 } 200
  Test-Scroll 'fast up' -1 { Turn 50 10 -1 } 200
  Test-Scroll 'slowly up' -1 { Turn 15 90 -1 }
  Test-Scroll 'back and forth' 0 { 1..5 | ForEach-Object { Turn 12 10 1; Start-Sleep -Milliseconds 120; Turn 10 10 -1; Start-Sleep -Milliseconds 120 } }
  Test-Scroll 'far down' 1 { Turn 200 4 1 } 1000
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
