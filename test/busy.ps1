# Scrolls while a script of the page holds everything up for 3 s, also right after the page opened: the picture goes on sliding, sharp after 100 ms at most, and ends where the page is.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8816)
$ErrorActionPreference = 'Stop'
$MoreCode = "`n" + (Get-Content -Raw "$PSScriptRoot\scroll.cs"); . "$PSScriptRoot\win.ps1"
$script:fails = 0; $script:runs = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Check($what, $ok, $more) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) ${what}: $more" }

function Test-Busy($what, $way, $turns, $pause, [switch]$running) {
  $app.Refresh(); $before = $app.MainWindowTitle; if (!$running) { [W]::Click($h, 600, 95) }; $sw = [Diagnostics.Stopwatch]::StartNew(); Start-Sleep -Milliseconds 200
  [Film]::Start($h, "$Shots\busy-$what"); Start-Sleep -Milliseconds 150
  1..$turns | ForEach-Object { [W]::Wheel($h, 600, 400, -120 * $way); Start-Sleep -Milliseconds $pause }
  while ($sw.ElapsedMilliseconds -lt 2400) { Start-Sleep -Milliseconds 20 }
  $app.Refresh(); $still = $app.MainWindowTitle -eq $before; [Film]::Stop(); [W]::Shot($h, "$Shots\busy-$what.png")
  $seen = [Film]::Report($way); $first = [Film]::Looks[0].At; $last = [Film]::Last
  Check "$what, it moves while the script runs" ($still -and [math]::Abs($last - $first) -gt 800) "from $first to $last"
  Check "$what, sharp and whole" ($seen -match '^unclear (\d+) ms, torn 0 ms, side box twice 0 ms, elsewhere 0 ms, 0 jumps' -and [int]$Matches[1] -le 100) $seen
  Wait-Title "$what, the script ends" "*ran $((++$script:runs)) *" 6; Start-Sleep -Milliseconds 1500
  [Film]::Start($h, ''); Start-Sleep -Milliseconds 300; [Film]::Stop(); $app.Refresh(); $page = [double]($app.MainWindowTitle -replace '^Scroll (\d+).*', '$1')
  Check "$what, the page is where the picture is" ([math]::Abs([Film]::Last - $page) -lt 6) "shows $([Film]::Last), the page is at $page"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/bands?busy"; Wait-Title 'the page opens' 'Scroll*' 20
  Test-Busy 'from the start' 1 20 60 -running
  Test-Busy 'down' 1 20 60
  Test-Busy 'up' -1 12 60
  Test-Busy 'fast down' 1 30 15
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
