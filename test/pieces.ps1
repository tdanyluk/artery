# A page hands a video over in pieces (MediaSource), changes its quality, jumps and ends it. Needs the ffmpeg folder.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8797, [int]$Secs = 45)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\pieces.py`"", $Port -PassThru -WindowStyle Hidden
$log = @(); $shot = $false
try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($log -notcontains 'done' -and $sw.Elapsed.TotalSeconds -lt $Secs) {
    Start-Sleep -Milliseconds 200; $log = @(Invoke-RestMethod "http://127.0.0.1:$Port/log" | ForEach-Object { $_ })
    if (!$shot -and ($log -join ' ') -match 'changes the quality') { $shot = $true; New-Item -ItemType Directory -Force $Shots | Out-Null; [W]::Shot($h, "$Shots\pieces.png") }
  }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
$log; $fails = @($log | Where-Object { $_ -like 'FAIL*' }).Count + $(if ($log -notcontains 'done') { 1 } else { 0 })
"$fails failed"; exit $fails
