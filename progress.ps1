# Shows how the engine build is doing: its steps, how long they take, memory, pauses and questions.
# It reads the build's output (.work\local-build.log) and compares it with the finished build in
# .work\build-logs that had to check about as much. -Once prints it a single time.
param([switch]$Once, [string]$Log = "$PSScriptRoot\.work\local-build.log")
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$steps = [ordered]@{ check = 'Check the code'; plan = 'Collect what the engine needs'; code = 'Generate the code'; parts = 'Write the parts'; link = 'Put it together' }

function Format-Span($s) { $s = [int][Math]::Max(0, $s); '{0}:{1:00}' -f [Math]::Floor($s / 60), ($s % 60) }
function Format-Left($s) { if ($s -lt 50) { "less than a minute" } elseif ($s -lt 100) { 'about a minute' } else { "about $([Math]::Round($s / 60)) minutes" } }

function Read-Log($path) {
  $file = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite'); $reader = New-Object IO.StreamReader $file
  try { $reader.ReadToEnd() -split "`r?`n" } finally { $reader.Dispose() }
}

# The seconds each step of a finished build took, from the compiler's own table.
function Get-Past($path) {
  $lines = Read-Log $path; $ms = @{}; $all = 0
  foreach ($l in $lines) {
    if ($l -match '^([a-z_]+) +([0-9.]+) +[0-9.]+ +\d+ ') { $ms[$Matches[1]] = [double]$Matches[2] / 1000 }
    elseif ($l -match '^profile: wall ([0-9.]+) ms') { $all = [double]$Matches[1] / 1000 }
  }
  if (!$all -or !($lines -match '^ok: built')) { return }
  $past = [ordered]@{ check = 0; plan = 0; code = $ms.emit; parts = $ms.clang; link = $ms.link }
  foreach ($k in 'discover', 'read', 'stage', 'select', 'prepare', 'check') { $past.check += $ms[$k] }
  $past.plan = [Math]::Max(1, $all - $past.check - $past.code - $past.parts - $past.link)
  [pscustomobject]@{ Checks = Get-Checks $lines; Steps = $past; All = $all }
}
function Get-Checks($lines) { foreach ($l in $lines) { if ($l -match '^query files=.* checks=(\d+)') { return [int]$Matches[1] } }; -1 }

# The past build most like this one. Before the check has ended, a long check means a big build.
function Select-Past($pasts, $checks, $seconds) {
  if ($checks -lt 0) { $checks = if ($seconds -lt 75) { 1 } else { 30000 } }
  $pasts | Sort-Object { [Math]::Abs([Math]::Log(1 + $checks) - [Math]::Log(1 + $_.Checks)) }, { -$_.Order } | Select-Object -First 1
}

# What the output says: when each step began, the last measurements, a pause that lasts, and the end.
function Read-Build($path) {
  $b = @{ Began = [ordered]@{}; Lines = Read-Log $path; Ask = ''; End = ''; Refused = 0 }; $time = $null
  foreach ($l in $b.Lines) {
    if ($l -match '^(\d\d:\d\d:\d\d) ') { $time = [datetime]$Matches[1]; if (!$b.Began.Count) { $b.Began.check = $time } }
    if ($l -match '^\S+ work (\d+) s, (\d+) pauses \((\d+) s\); build peak (\d+) MB, may hold (\d+) MB of RAM; PC has (\d+) MB RAM and (\d+) MB') { $b.Pauses = [int]$Matches[2]; $b.PausedSec = [int]$Matches[3]; $b.Ram = [int]$Matches[6]; $b.Free = [int]$Matches[7]; $b.Last = $time }
    elseif ($l -match 'ASK: .*because of (.*?) \(\d') { $b.Ask = $Matches[1] } elseif ($l -match '^\S+ memory in use: (.*)') { $b.Users = $Matches[1] } elseif ($l -match ' goes on$') { $b.Ask = '' }
    elseif ($l -match '^query files=') { $b.Began.plan = $time } elseif ($l -match '^query_release') { $b.Began.code = $time }
    elseif ($l -match '^\[\w+\] rejected') { $b.Refused++ } elseif ($l -match '^exit (\S+) after (\d+) s') { $b.End = $Matches[1]; $b.Took = [int]$Matches[2] }
  }
  $b.Checks = Get-Checks $b.Lines; $b
}

# The last two steps don't show in the output, but their programs do.
function Add-Programs($b, $compiler) {
  $names = @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($compiler.Id)" -ErrorAction SilentlyContinue).Name
  if ($b.Began.Contains('code')) {
    if ($names -match '^clang' -and !$script:parts) { $script:parts = Get-Date }
    if ($names -match 'lld|^link|^ld' -and !$script:link) { $script:link = Get-Date }
    if ($script:parts) { $b.Began.parts = $script:parts }; if ($script:link) { $b.Began.link = $script:link }
  }
}

function Get-Estimate($b, $past, $now) {
  $on = @($b.Began.Keys)[-1]; $left = 0; $before = $true; $late = $false
  foreach ($k in $steps.Keys) {
    if ($k -eq $on) { $before = $false; $spent = ($now - $b.Began[$k]).TotalSeconds; $left += [Math]::Max(0, $past.Steps[$k] - $spent); $late = $spent -gt $past.Steps[$k] * 1.25 + 20 }
    elseif (!$before) { $left += $past.Steps[$k] }
  }
  @{ On = $on; Left = $left; Late = $late; Part = [Math]::Min(0.99, 1 - $left / $past.All) }
}

function Show-Steps($b, $past, $e, $now) {
  $keys = @($steps.Keys); $state = 'done'
  foreach ($k in $keys) {
    $usual = if ($past) { "usually $(Format-Span $past.Steps[$k])" }
    if ($k -eq $e.On) { $state = 'next'; $mark = [char]0x25BA; $color = 'White'; $took = Format-Span ($now - $b.Began[$k]).TotalSeconds }
    elseif ($state -eq 'done') { $mark = [char]0x221A; $color = 'Green'; $later = $keys | Where-Object { $b.Began.Contains($_) -and $keys.IndexOf($_) -gt $keys.IndexOf($k) } | Select-Object -First 1
      $took = if ($b.Began.Contains($k)) { Format-Span ($b.Began[$later] - $b.Began[$k]).TotalSeconds } else { '' } }
    else { $mark = ' '; $color = 'DarkGray'; $took = '' }
    Write-Host ("  $mark {0,-32}{1,6}   $usual" -f $steps[$k], $took).PadRight(74) -ForegroundColor $color
  }
}

function Show-Running($b, $pasts, $compiler) {
  $now = Get-Date; $all = ($now - $compiler.StartTime).TotalSeconds; Add-Programs $b $compiler
  $b.Began.check = $compiler.StartTime
  $past = Select-Past $pasts $b.Checks $all; $e = if ($past) { Get-Estimate $b $past $now } else { @{ On = @($b.Began.Keys)[-1]; Part = 0 } }
  $kind = if ($b.Checks -ge 0) { if ($b.Checks -lt 2000) { "small rebuild" } else { "big build, $($b.Checks) functions to check" } } elseif ($all -lt 75) { 'finding out what changed' } else { 'big build' }
  $n = [int](40 * $e.Part); $bar = ([string][char]0x2588 * $n) + ([string][char]0x2591 * (40 - $n))
  $left = if (!$past) { 'no earlier build to compare with' } elseif ($e.Late) { "this step takes longer than usual; at least $(Format-Left $e.Left)" } else { "$(Format-Left $e.Left) left" }
  Write-Host ("  Artery engine: $kind").PadRight(74) -ForegroundColor Cyan
  Write-Host ("  $bar {0,3}%  $left" -f [int](100 * $e.Part)).PadRight(90) -ForegroundColor $(if ($e.Late) { 'Yellow' } else { 'Red' })
  Write-Host (' ' * 74); Show-Steps $b $past $e $now; Write-Host (' ' * 74)
  Write-Host ("  Time $(Format-Span $all), of it paused $(Format-Span $b.PausedSec) in $([int]$b.Pauses) pauses").PadRight(74)
  Write-Host ("  Memory: the build uses {0:N1} GB; free RAM {1:N1} GB, with swap {2:N1} GB" -f ($compiler.PagedMemorySize64 / 1GB), ($b.Ram / 1024), ($b.Free / 1024)).PadRight(74)
  $note = if ($b.Ask) { "  PAUSED: $($b.Ask). It goes on by itself when that is over. Press G to go on now.$(if ($b.Users) { "`n  In use: $($b.Users)" })" } elseif ($b.Refused) { "  The compiler refused $($b.Refused) places in the code." } else { '' }
  Write-Host $note.PadRight(100) -ForegroundColor Yellow
}

function Show-Ended($b) {
  $ok = $b.End -eq '0'
  if ($ok) { Write-Host "  The engine is built: $(Format-Span $b.Took), of it paused $(Format-Span $b.PausedSec)." -ForegroundColor Green }
  elseif ($b.End) { Write-Host "  The last build failed after $(Format-Span $b.Took)$(if ($b.Refused) { "; the compiler refused $($b.Refused) places in the code" })." -ForegroundColor Red }
  else { Write-Host '  No build is running.' }
  if (!$ok -and $b.End) { $b.Lines | Where-Object { $_ -match '^\[\w+\] rejected|^error' } | Select-Object -First 5 | ForEach-Object { "    $($_.Substring(0, [Math]::Min(150, $_.Length)))" } }
}

$order = 0
$pasts = @(Get-ChildItem "$PSScriptRoot\.work\build-logs\*.log" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | ForEach-Object { $p = Get-Past $_.FullName; if ($p) { $p | Add-Member Order ($order++) -PassThru } })
$running = $null; if (!$Once) { Clear-Host }
while ($true) {
  $compiler = Get-Process blood -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$PSScriptRoot\.tools\b21*" } | Sort-Object StartTime | Select-Object -Last 1
  if (!(Test-Path $Log)) { '  No build has run yet.'; break }
  $b = Read-Build $Log
  if (!$Once) { if ([bool]$compiler -ne $running) { Clear-Host; $parts = $link = $null }; [Console]::SetCursorPosition(0, 0); ' ' * 60 }
  if ($compiler -and !$b.End) { Show-Running $b $pasts $compiler } else { Show-Ended $b }
  if ($Once) { break }
  $running = [bool]$compiler
  for ($i = 0; $i -lt 10; $i++) { if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'G' -and $b.Ask) { New-Item "$PSScriptRoot\.work\build-continue" -Force | Out-Null }; Start-Sleep -Milliseconds 200 }
}
