# End-to-end test: starts Artery on a local page and drives its window with posted messages,
# so your own mouse and keyboard are never touched. Needs Python for the test site.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8791)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
New-Item -ItemType Directory -Force $Shots | Out-Null
$base = "http://127.0.0.1:$Port"
$script:fails = 0
function Get-Log { (Invoke-RestMethod "$base/log") -join "`n" }
function Wait-Log($what, $pattern, $seconds = 10) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalSeconds -lt $seconds) { if ((Get-Log) -match $pattern) { "PASS $what ($($sw.ElapsedMilliseconds) ms)"; return }; Start-Sleep -Milliseconds 40 }
  $script:fails++; "FAIL $what; the page saw: $(((Get-Log) -split "`n" | Select-Object -Last 6) -join ' | ')"
}
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
$app = $null
try {
  Start-Sleep -Milliseconds 700
  $app = Start-Process $Exe -ArgumentList "$base/" -PassThru -RedirectStandardError "$Shots\stderr.txt"
  Wait-Log 'page opens' 'size:' 30
  $app.Refresh(); $h = $app.MainWindowHandle
  Start-Sleep -Milliseconds 700; [W]::Shot($h, "$Shots\1-open.png")
  # The page starts 86 points below the top of the window.
  [W]::Click($h, 150, 86 + 85); Wait-Log 'button click' '(?m)^click'
  [W]::Click($h, 150, 86 + 165); [W]::Type($h, 'hello'); Wait-Log 'typing' 'input:hello'
  [W]::Key($h, 13); Wait-Log 'Enter key' '(?m)^enter'
  [W]::Wheel($h, 600, 400, -120); Wait-Log 'scrolling' 'scroll:[1-9]'
  Start-Sleep -Milliseconds 400; [W]::Shot($h, "$Shots\2-scrolled.png")
  1..40 | ForEach-Object { [W]::Wheel($h, 600, 400, 120) }; Start-Sleep -Milliseconds 900
  [W]::Click($h, 150, 86 + 245); Wait-Log 'link' '(?m)^two'
  Start-Sleep -Milliseconds 700; $app.Refresh(); [W]::Shot($h, "$Shots\3-two.png")
  if ($app.MainWindowTitle -like 'Page two*') { 'PASS window title' } else { $script:fails++; "FAIL window title: $($app.MainWindowTitle)" }
  $before = ([regex]::Matches((Get-Log), 'size:')).Count
  [W]::Click($h, 30, 62); Start-Sleep -Milliseconds 1500; $app.Refresh(); [W]::Shot($h, "$Shots\4-back.png")
  if ($app.MainWindowTitle -like 'Page one*') { 'PASS Back button' } else { $script:fails++; "FAIL Back button: $($app.MainWindowTitle)" }
  # One click selects the old address.
  [W]::Click($h, 500, 62); Start-Sleep -Milliseconds 80; [W]::Type($h, "$base/anim"); [W]::Key($h, 13); Wait-Log 'address bar' 'raf:'
  "INFO window: $([W]::Rate($h, 100, 100, 3000)); page: $(([regex]::Matches((Get-Log), 'raf:\d+') | Select-Object -Last 1).Value)"
  $all = @($app.Id) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($app.Id)" | ForEach-Object { $_.ProcessId; Get-CimInstance Win32_Process -Filter "ParentProcessId=$($_.ProcessId)" | ForEach-Object ProcessId })
  $mb = Get-Process -Id $all -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Name) $([int]($_.WorkingSet64/1MB)) MB" }
  "INFO memory: $($mb -join ', ')"
  [W]::PostMessageW($h, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
  if ($app.WaitForExit(5000)) { 'PASS window closes' } else { $script:fails++; 'FAIL window closes' }
  Start-Sleep -Milliseconds 800
  $left = @(Get-Process -Id $all -ErrorAction SilentlyContinue)
  if ($left.Count -eq 0) { 'PASS engine ends with the window' } else { $script:fails++; "FAIL still running: $($left.Name -join ', ')" }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
