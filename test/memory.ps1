# Opens a page in Artery and in a fresh Chrome (own empty profile, no extensions) and measures the memory of all their
# processes. Only ends what it started. usage: memory.ps1 -Url https://telex.hu/ -Secs 20
param([string]$Url = 'https://telex.hu/', [int]$Secs = 20, [string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [string[]]$Which = @('Chrome', 'Artery'))
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$chrome = "$env:ProgramFiles\Google\Chrome\Application\chrome.exe", "${env:ProgramFiles(x86)}\Google\Chrome\Application\chrome.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-memory.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue

# The process and everything it started.
function Get-Family($id) {
  $all = @(Get-CimInstance Win32_Process | Select-Object ProcessId, ParentProcessId); $ids = @($id)
  for ($i = 0; $i -lt $ids.Count; $i++) { $ids += @($all | Where-Object { $_.ParentProcessId -eq $ids[$i] -and $ids -notcontains $_.ProcessId } | ForEach-Object ProcessId) }
  $ids
}
function Measure-Family($name, $id) {
  $ids = Get-Family $id
  $rows = Get-CimInstance Win32_PerfFormattedData_PerfProc_Process | Where-Object { $ids -contains $_.IDProcess }
  $sum = { param($p) [int](($rows | Measure-Object $p -Sum).Sum / 1MB) }
  [pscustomobject]@{ Browser = $name; Processes = @($rows).Count; 'Reserved MB' = & $sum PrivateBytes; 'In RAM, own MB' = & $sum WorkingSetPrivate }
  foreach ($r in $rows | Sort-Object PrivateBytes -Descending) { Write-Verbose "$($r.Name) $([int]($r.PrivateBytes / 1MB)) MB" -Verbose }
}

foreach ($name in $Which) {
  if ($name -eq 'Chrome') {
    $profile = "$env:TEMP\artery-chrome-$PID"
    $app = Start-Process $chrome "--user-data-dir=`"$profile`"", '--no-first-run', '--no-default-browser-check', '--disable-search-engine-choice-screen', '--window-size=1200,800', $Url -PassThru
  } else { $app = Start-Process $Exe $Url -PassThru }
  Start-Sleep $Secs; $app.Refresh()
  Measure-Family $name $app.Id
  if ($app.MainWindowHandle -ne 0) { [W]::Shot($app.MainWindowHandle, "$Shots\memory-$name.png") }
  $ids = Get-Family $app.Id; $app.CloseMainWindow() | Out-Null; Start-Sleep 2
  $ids | ForEach-Object { Stop-Process -Id $_ -Force -ErrorAction SilentlyContinue }
  if ($name -eq 'Chrome') { Start-Sleep 1; Remove-Item $profile -Recurse -Force -ErrorAction SilentlyContinue }
}
