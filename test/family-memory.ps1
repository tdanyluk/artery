# Samples a process and all its children until it is stopped. Each line: memory reserved in MB by all of them, by those that
# only draw pages (Chrome's renderers; our engine's processes all do), then the processor seconds used so far by both groups.
param([int]$Id)
$cpu = @{}; $pages = @{}
while ($true) {
  $all = @(Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId, PrivatePageCount, KernelModeTime, UserModeTime, CommandLine, Name)
  $ids = @($Id)
  for ($i = 0; $i -lt $ids.Count; $i++) { $ids += @($all | Where-Object { $_.ParentProcessId -eq $ids[$i] -and $ids -notcontains $_.ProcessId } | ForEach-Object ProcessId) }
  $family = @($all | Where-Object { $ids -contains $_.ProcessId })
  # Processes that ended keep what they had used when last seen.
  foreach ($p in $family) { $cpu[$p.ProcessId] = ($p.KernelModeTime + $p.UserModeTime) / 1e7; $pages[$p.ProcessId] = $p.Name -ne 'chrome.exe' -or $p.CommandLine -match '--type=renderer' }
  $mb = { param($list) [int](($list | Measure-Object PrivatePageCount -Sum).Sum / 1MB) }
  $sec = { param($keys) [math]::Round(($keys | ForEach-Object { $cpu[$_] } | Measure-Object -Sum).Sum, 2).ToString([cultureinfo]::InvariantCulture) }
  "$(& $mb $family) $(& $mb ($family | Where-Object { $pages[$_.ProcessId] })) $(& $sec @($cpu.Keys)) $(& $sec @($cpu.Keys | Where-Object { $pages[$_] }))"
}
