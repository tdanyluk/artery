# Plays a video and a (very quiet) sound in the real window. Needs the ffmpeg folder next to the program.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8796)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$base = "http://127.0.0.1:$Port"; $script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\media.py`"", $Port -PassThru -WindowStyle Hidden

function Get-Log { (Invoke-RestMethod "$base/log") -join "`n" }
function Get-Time($n) { $all = [regex]::Matches((Get-Log), '(?m)^time ([\d.]+) ([\d.]+)'); if ($all.Count) { [double]$all[$all.Count - 1].Groups[$n].Value } else { 0 } }
function Test-That($what, $ok, $why) { if ($ok) { "PASS $what ($why)" } else { $script:fails++; "FAIL $what ($why)" } }
function Wait-Log($what, $pattern, $seconds = 8) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalSeconds -lt $seconds) { if ((Get-Log) -match $pattern) { "PASS $what ($($sw.ElapsedMilliseconds) ms): $($Matches[0])"; return }; Start-Sleep -Milliseconds 40 }
  $script:fails++; "FAIL $what; the page saw: $(((Get-Log) -split "`n" | Select-Object -Last 5) -join ' | ')"
}

# The page starts 86 points below the top of the window.
function Test-Video {
  Wait-Log 'video opens' '(?m)^v loadedmetadata.*'
  [W]::Click($h, 720, 86 + 85); Wait-Log 'video plays' '(?m)^v playing.*'
  $from = Get-Time 1; $sw = [Diagnostics.Stopwatch]::StartNew(); $rate = [W]::Rate($h, 280, 86 + 280, 3000); $moved = (Get-Time 1) - $from
  [W]::Shot($h, "$Shots\media-1-playing.png")
  Test-That 'its clock runs' ([Math]::Abs($moved - $sw.Elapsed.TotalSeconds) -lt 0.7) "$([Math]::Round($moved, 2)) s in $([Math]::Round($sw.Elapsed.TotalSeconds, 2)) s"
  Test-That 'its picture moves' ([int]($rate -replace ' .*') -ge 15) $rate
  [W]::Wheel($h, 280, 700, -120); Start-Sleep -Milliseconds 900; [W]::Shot($h, "$Shots\media-2-scrolled.png")
  [W]::Wheel($h, 280, 700, 120); [W]::Wheel($h, 280, 700, 120); Start-Sleep -Milliseconds 900
  [W]::Click($h, 720, 86 + 85); Wait-Log 'video pauses' '(?m)^v pause.*'
  Start-Sleep -Milliseconds 400; $at = Get-Time 1; Start-Sleep -Milliseconds 700; Test-That 'its clock stops' ((Get-Time 1) -eq $at) "$at s"
  [W]::Click($h, 720, 86 + 165); Wait-Log 'video jumps to the middle' '(?m)^v seeked.*'
}
function Test-Sound {
  [W]::Click($h, 720, 86 + 245); Wait-Log 'sound plays' '(?m)^sound resolved'
  $from = Get-Time 2; Start-Sleep -Milliseconds 1500; $moved = (Get-Time 2) - $from; Test-That 'its clock runs' ($moved -gt 0.9 -and $moved -lt 2.2) "$([Math]::Round($moved, 2)) s in 1.5 s"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "$base/"; Wait-Title 'page opens' 'Media*' 20
  Test-Video; Test-Sound
  [W]::PostMessageW($h, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
  Test-That 'window closes while a sound plays' $app.WaitForExit(5000) 'within 5 s'
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
