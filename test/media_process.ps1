# The process that plays sound and video: what it may do, what happens when it dies, and that nothing of it stays. box.cs.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8870)
$ErrorActionPreference = 'Stop'; $MoreCode = "`n" + (Get-Content -Raw "$PSScriptRoot\box.cs"); . "$PSScriptRoot\win.ps1"; $script:fails = 0
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\media.py`"", $Port -PassThru -WindowStyle Hidden
function Test-That($what, $ok, $why) { if ($ok) { "PASS $what ($why)" } else { $script:fails++; "FAIL $what ($why)" } }
function Get-Log { (Invoke-RestMethod "http://127.0.0.1:$Port/log") -join "`n" }
# The page tells of `$pattern` for the `$nth` time.
function Wait-Log($what, $pattern, $nth = 1, $seconds = 8) { $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalSeconds -lt $seconds) { $all = [regex]::Matches((Get-Log), $pattern); if ($all.Count -ge $nth) { "PASS $what ($($sw.ElapsedMilliseconds) ms): $($all[$nth - 1].Value)"; return }; Start-Sleep -Milliseconds 30 }
  $script:fails++; "FAIL $what; the page saw: $(((Get-Log) -split "`n" | Select-Object -Last 5) -join ' | ')" }
function Find-Media { @((Get-CimInstance Win32_Process -Filter "ParentProcessId=$($app.Id)" | Where-Object CommandLine -like '*--artery-media*').ProcessId | Where-Object { $_ }) }
function Play-Next { [W]::Click($h, 720, 86 + 325) }

function Test-Rights($id) {
  $limits = [Box]::Limits($id); Test-That 'it has few rights' ($limits -eq 'container 1, strict 1, uses 6, level 4096, no children 1, no new code 1') $limits
  $own = "$env:TEMP\artery-secret-$Port.txt"; 'secret' | Out-File $own
  foreach ($path in $own, $env:USERPROFILE, [Environment]::GetFolderPath('MyDocuments'), $Exe) { $e = [Box]::Try($id, $path, $false); Test-That "it can't open $path" ($e -eq 5) "error $e" }
  Remove-Item $own; $files = Join-Path (Split-Path $Exe) 'ffmpeg'
  $e = [Box]::Try($id, "$files\LICENSE.txt", $false); Test-That "it can read FFmpeg's files" ($e -eq 0) "error $e"
  $e = [Box]::Try($id, "$files\LICENSE.txt", $true); Test-That "and can't change them" ($e -eq 5) "error $e"
  $there = @((Get-Process -Id $id).Modules.ModuleName -like 'av*').Count; $here = @((Get-Process -Id $app.Id).Modules.ModuleName -like 'av*-*').Count
  Test-That 'only it has FFmpeg' ($there -eq 3 -and $here -eq 0) "$there libraries there, $here in the window"
}

try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/"; Wait-Title 'page opens' 'Media*' 20
  [W]::Click($h, 720, 86 + 85); Wait-Log 'video plays' '(?m)^v playing.*'
  $ids = Find-Media; Test-That 'one process plays' ($ids.Count -eq 1) "$ids"; Test-Rights $ids[0]
  Stop-One $ids[0]; Wait-Log 'when it dies the page gets an error' '(?m)^v error.*code 3.*'; Start-Sleep -Milliseconds 300; [W]::Shot($h, "$Shots\media-process-died.png")
  Play-Next; Wait-Log 'and the next video plays' '(?m)^v playing.*' 2; $new = Find-Media; Test-That 'in a new process' ($new.Count -eq 1 -and $new[0] -ne $ids[0]) "$new"
  Stop-One $new[0]; Wait-Log 'it dies again' '(?m)^v error.*code 3.*' 2; Play-Next; Wait-Log 'the next one plays' '(?m)^v playing.*' 3
  Stop-One (Find-Media)[0]; Wait-Log 'it dies a third time' '(?m)^v error.*code 3.*' 3; Play-Next; Wait-Log 'now there is no new one' '(?m)^v error.*code 4.*'
  Test-That 'and the window goes on' ((Find-Media).Count -eq 0 -and $app.Responding) "$($app.MainWindowTitle)"
  Stop-Process -Id $app.Id -Force; Start-Sleep -Milliseconds 300

  Start-App "http://127.0.0.1:$Port/"; Wait-Title 'a new window opens' 'Media*' 20; [W]::Click($h, 720, 86 + 245); Wait-Log 'a sound plays' '(?m)^sound resolved'
  $ids = @(Get-Family).Id; $mine = Find-Media; [W]::PostMessageW($h, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null; $closed = $app.WaitForExit(5000); Start-Sleep -Milliseconds 200
  $left = @(Find-Left $ids | Where-Object { $_ }); Test-That 'nothing stays when the window closes' ($closed -and $mine.Count -eq 1 -and !$left.Count) "left: $left"
  Start-App "http://127.0.0.1:$Port/"; Wait-Title 'one more' 'Media*' 20; [W]::Click($h, 720, 86 + 245); Wait-Log 'a sound plays' '(?m)^sound resolved' 2
  $mine = Find-Media; Stop-Process -Id $app.Id -Force; $sw = [Diagnostics.Stopwatch]::StartNew()
  do { Start-Sleep -Milliseconds 20; $left = @(Find-Left $mine | Where-Object { $_ }) } while ($left.Count -and $sw.ElapsedMilliseconds -lt 2000)
  Test-That 'nor when it is killed' ($mine.Count -eq 1 -and !$left.Count) "$($sw.ElapsedMilliseconds) ms, left: $left"
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
