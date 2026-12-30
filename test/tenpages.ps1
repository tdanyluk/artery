# Opens 10 popular sites in 10 tabs, one every few seconds, and measures the memory of all the browser's processes after each.
# Chrome runs with an empty profile of its own. Only ends what it started. usage: tenpages.ps1 -Browser Chrome|Artery
param([string]$Browser = 'Artery', [string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [int]$Each = 4000, [int]$Last = 20, [string]$Shots = "$PSScriptRoot\shots", [string]$Only, [string]$Out = "$PSScriptRoot\..\.work\tenpages.csv")
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
$sites = 'www.google.com', 'www.youtube.com', 'en.wikipedia.org/wiki/Main_Page', 'www.reddit.com', 'www.amazon.com', 'github.com', 'www.bbc.com', 'edition.cnn.com', 'www.ebay.com', 'telex.hu'
if ($Only) { $sites = @($sites | Where-Object { $_ -match $Only }) } # a pattern, to leave out sites that give one browser another page
$chrome = "$env:ProgramFiles\Google\Chrome\Application\chrome.exe"; $profile = "$env:TEMP\artery-chrome-$PID"
$chromeArgs = "--user-data-dir=`"$profile`"", '--no-first-run', '--no-default-browser-check', '--disable-search-engine-choice-screen', '--window-size=1200,800'
$env:ARTERY_SETTINGS = "$env:TEMP\artery-test-ten.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue

function Get-Family($id) {
  $all = @(Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId); $ids = @($id)
  for ($i = 0; $i -lt $ids.Count; $i++) { $ids += @($all | Where-Object { $_.ParentProcessId -eq $ids[$i] -and $ids -notcontains $_.ProcessId } | ForEach-Object ProcessId) }
  $ids
}
function Add-Row($tabs, $site) {
  $ids = Get-Family $app.Id
  # Only what draws the pages: our engine without the window, Chrome's renderers without its window and helpers.
  $engine = @(Get-CimInstance Win32_Process -Property ProcessId, Name, CommandLine | Where-Object { $ids -contains $_.ProcessId -and ($_.Name -eq 'blood-browser.exe' -or $_.CommandLine -match '--type=renderer') } | ForEach-Object ProcessId)
  $rows = @(Get-CimInstance Win32_PerfFormattedData_PerfProc_Process | Where-Object { $ids -contains $_.IDProcess })
  $sum = { param($p) [int](($rows | Measure-Object $p -Sum).Sum / 1MB) }; $app.Refresh()
  $row = [pscustomobject]@{ browser = $Browser; tabs = $tabs; site = $site; seconds = [int]$clock.Elapsed.TotalSeconds; processes = $rows.Count; reserved_mb = & $sum PrivateBytes; ram_mb = & $sum WorkingSetPrivate; engine_mb = [int](($rows | Where-Object { $engine -contains $_.IDProcess } | Measure-Object PrivateBytes -Sum).Sum / 1MB); window_mb = [int]($app.PrivateMemorySize64 / 1MB); title = $app.MainWindowTitle }
  $row | Export-Csv $Out -Append -NoTypeInformation -Encoding UTF8
  "{0,2} tabs {1,-34} {2,3} s {3,3} processes  reserved {4,5} MB  in RAM {5,5} MB  engine only {7,5} MB   {6}" -f $tabs, $site, $row.seconds, $row.processes, $row.reserved_mb, $row.ram_mb, $row.title, $row.engine_mb
}
# The plus follows the tabs until they fill the window.
function Open-Tab($n) {
  foreach ($x in $(if ($n -lt 6) { 22 + 212 * $n - 1 + $n * 0 } else { 1177, 1168, 1186, 1158 })) {
    [W]::Click($h, $x, 22); Start-Sleep -Milliseconds 350; $app.Refresh(); if ($app.MainWindowTitle -eq 'Artery') { return }
  }
  "NOTE no empty tab after tab $n; the title is '$($app.MainWindowTitle)'"
}
function Open-Site($i) {
  $url = "https://$($sites[$i])"
  if ($Browser -eq 'Chrome') { $p = Start-Process $chrome ($chromeArgs + $url) -PassThru; if ($i -eq 0) { $script:app = $p } }
  elseif ($i -eq 0) { Start-App $url }
  else { Open-Tab $i; [W]::Type($h, $sites[$i]); [W]::Key($h, 13) }
}

$clock = [Diagnostics.Stopwatch]::StartNew()
try {
  for ($i = 0; $i -lt $sites.Count; $i++) { Open-Site $i; Start-Sleep -Milliseconds $Each; Add-Row ($i + 1) $sites[$i] }
  Start-Sleep $Last; Add-Row $sites.Count 'at rest'
  $app.Refresh(); [W]::Shot($app.MainWindowHandle, "$Shots\ten-$Browser.png")
} finally {
  $ids = Get-Family $app.Id; $app.CloseMainWindow() | Out-Null; Start-Sleep 2
  $ids | ForEach-Object { Stop-Process -Id $_ -Force -ErrorAction SilentlyContinue }
  if ($Browser -eq 'Chrome') { Start-Sleep 1; Remove-Item $profile -Recurse -Force -ErrorAction SilentlyContinue }
}
