# Films the window while hard pages scroll, also while they load, and looks for torn pictures: tear.cs.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8817, [string]$Url = '')
$ErrorActionPreference = 'Stop'
$MoreCode = "`n" + (Get-Content -Raw "$PSScriptRoot\tear.cs")
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Turn($n, $ms, $way) { 1..$n | ForEach-Object { [W]::Wheel($h, 550, 400, -120 * $way); Start-Sleep -Milliseconds $ms } }
function Film($what, [scriptblock]$do) {
  [Tear]::Start($h); & $do; Start-Sleep -Milliseconds 700; [Tear]::Stop()
  $said = [Tear]::Report("$Shots\tear-$($what -replace ' ', '-')"); $ok = $said -match '^0 of (\d+) torn.*?(\d+) moving' -and [int]$Matches[2] -gt 5
  if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what ($said)"
}
try {
  Start-Sleep -Milliseconds 700
  [Tear]::Left = 270; [Tear]::Right = 850
  Start-App $(if ($Url) { $Url } else { "http://127.0.0.1:$Port/hard" }); Start-Sleep -Milliseconds 900
  Film 'down while loading' { Turn 40 50 1 }
  Film 'up while loading' { Turn 25 50 -1 }
  Start-Sleep 3
  Film 'slowly down' { Turn 20 70 1 }
  # Faster, and two looks have too little in common to be compared; scroll.ps1 goes faster.
  Film 'fast down' { Turn 50 24 1 }
  Film 'fast up' { Turn 40 24 -1 }
  "$script:fails failed"
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; if (!$site.HasExited) { Stop-Process -Id $site.Id -Force } }
exit $script:fails
