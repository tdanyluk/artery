# Clicks between pages quickly, in the real window: the page may never be empty, and the last click has to win soon.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8794)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden

# Does something quickly many times while the page area is watched, then checks that the window still answers.
function Test-Quick($what, $times, $pause, [scriptblock]$do) {
  [W]::Watch($h, "$Shots\quick-$($what -replace '\W+', '-').png")
  1..$times | ForEach-Object { & $do; Start-Sleep -Milliseconds $pause }
  Start-Sleep -Milliseconds 1500; $seen = [W]::Watched()
  if ([W]::Empties -eq 0) { "PASS ${what}: never empty" } else { $script:fails++; "FAIL ${what}: $seen" }
  $app.Refresh(); $old = $app.MainWindowTitle; $sw = [Diagnostics.Stopwatch]::StartNew()
  [W]::Click($h, 300, 150)
  while ($sw.ElapsedMilliseconds -lt 5000 -and ($app.MainWindowTitle -eq $old -or $app.MainWindowTitle -notlike 'Quick*')) { Start-Sleep -Milliseconds 20; $app.Refresh() }
  if ($app.MainWindowTitle -like 'Quick*' -and $sw.ElapsedMilliseconds -lt 2500) { "PASS ${what}: the next click opens $($app.MainWindowTitle -replace ' - .*') after $($sw.ElapsedMilliseconds) ms" }
  else { $script:fails++; "FAIL ${what}: after $($sw.ElapsedMilliseconds) ms the title is '$($app.MainWindowTitle)', it was '$old'" }
  Start-Sleep -Milliseconds 900
}

try {
  Start-Sleep -Milliseconds 700; Start-App "$base/quick/1"; Wait-Title 'first page' 'Quick 1*' 20; Start-Sleep -Milliseconds 800
  Test-Quick 'slow clicks' 5 1300 { [W]::Click($h, 300, 150) }
  Test-Quick 'quick clicks' 16 220 { [W]::Click($h, 300, 150) }
  Test-Quick 'quick Back' 6 160 { [W]::Click($h, 27, 61) }
  Test-Quick 'Back and Forward' 5 200 { [W]::Click($h, 27, 61); Start-Sleep -Milliseconds 150; [W]::Click($h, 64, 61) }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
