# Hidden tabs sleep when memory is short, and come back where they were. One with typed text stays awake.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8812)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ctrl.ps1"
. "$PSScriptRoot\win.ps1"
$script:fails = 0
$folder = "$env:TEMP\artery-nap-$Port"; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $folder; $env:ARTERY_SETTINGS = "$folder\settings.json"
# Short of memory from 1 MB on, and hidden for long after half a second.
$env:ARTERY_NAP = '1,500'
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\server.py`"", $Port -PassThru -WindowStyle Hidden
function Open-Tab($page) { $null = [Keys2]::Ctrl($h, 0x54); Start-Sleep -Milliseconds 500; [W]::Type($h, "127.0.0.1:$Port/$page"); [W]::Key($h, 13) }
# The MB that Artery and all it started reserve.
function Get-FamilyMB {
  if ($env:ARTERY_LINUX) { return [int](Get-Family | Measure-Object MB -Sum).Sum }
  $all = @(Get-CimInstance Win32_Process | Select-Object ProcessId, ParentProcessId, PrivatePageCount); $ids = @($app.Id)
  for ($i = 0; $i -lt $ids.Count; $i++) { $ids += @($all | Where-Object { $_.ParentProcessId -eq $ids[$i] -and $ids -notcontains $_.ProcessId } | ForEach-Object ProcessId) }
  [int](($all | Where-Object { $ids -contains $_.ProcessId } | Measure-Object PrivatePageCount -Sum).Sum / 1MB)
}
try {
  Start-Sleep -Milliseconds 700
  Start-App "http://127.0.0.1:$Port/nap?a"; Wait-Title 'the first tab opens' 'Nap 1 at 0 *' 12
  Start-Sleep 1; 1..5 | ForEach-Object { [W]::Wheel($h, 600, 500, -120); Start-Sleep -Milliseconds 60 }
  Wait-Title 'and is scrolled' 'Nap 1 at [1-9][0-9][0-9]*'; Start-Sleep 1; $app.Refresh(); $was = $app.MainWindowTitle -replace 'Nap 1', 'Nap 2'
  Open-Tab 'nap?b'; Wait-Title 'the second tab opens' 'Nap 1 at 0 *'; Start-Sleep 1
  [W]::Click($h, 190, 170); [W]::Type($h, 'hello'); Wait-Title 'and has typed text' '* hello.*'
  Open-Tab 'two'; Wait-Title 'the third tab opens' 'Page two*'
  # The first page keeps 240 MB in its script.
  $before = Get-FamilyMB; Start-Sleep 24; $after = Get-FamilyMB
  if ($before - $after -gt 200) { "PASS its memory is free again ($before MB, then $after MB)" } else { $script:fails++; "FAIL its memory is free again ($before MB, then $after MB)" }
  [W]::Click($h, 60, 20); Wait-Title "the first tab slept and is back where it was ($was)" $was 10
  Start-Sleep 1; [W]::Shot($h, "$Shots\nap.png")
  [W]::Click($h, 280, 20); Wait-Title 'the one with text was left alone' 'Nap 1 at 0 hello.*'
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item $folder -Recurse -ErrorAction SilentlyContinue; $env:ARTERY_NAP = $null
}
"$script:fails failed"; exit $script:fails
