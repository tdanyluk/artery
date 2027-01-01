# The compiler's saved results: which sources the last good ones were made from, and how they are kept. Used by build-engine.ps1.
# A build works in $Store (.work\db2). A copy of it after the last good build lies in $Store-good, with built-from.txt: a sum of
# each source file. While a build runs, $Store-busy exists, so that one that was cut off is noticed by the next.

# Packages that nearly everything is built on. After a change there, one core checks nearly everything again, for over half an
# hour. From nothing all cores do it.
$Deep = 'pkg/awstls', 'pkg/netio', 'pkg/net', 'pkg/tls12', 'pkg/base', 'pkg/css', 'pkg/raster', 'pkg/paint', 'pkg/engine/js'

# The sum of every source file below $Root, by its path. Tests are left out: no build uses them.
function Get-Sums($Root) {
  $sums = @{}; $sha = [Security.Cryptography.SHA256]::Create(); $Root = (Resolve-Path $Root).Path.TrimEnd('\')
  foreach ($f in Get-ChildItem "$Root\pkg" -Recurse -File -Include *.blood, *.c, *.h, *.S, *.toml) {
    $name = $f.FullName.Substring($Root.Length + 1).Replace('\', '/')
    if ($name -match '_tests?\.blood$|/(tests?|bench)/') { continue }
    $sums[$name] = [BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($f.FullName))).Replace('-', '')
  }
  $sums
}

# What the last good results were made from; nothing when there are none.
function Read-Sums($Store) {
  $file = "$Store-good\built-from.txt"; if (!(Test-Path $file)) { return }
  $sums = @{}; foreach ($l in [IO.File]::ReadAllLines($file)) { $sum, $name = $l -split ' ', 2; $sums[$name] = $sum }; $sums
}

# The files that are new, changed or gone.
function Compare-Sums($old, $new) {
  @($new.Keys | Where-Object { $old[$_] -ne $new[$_] }) + @($old.Keys | Where-Object { !$new.ContainsKey($_) }) | Sort-Object
}

# Why a build has to start from nothing, or nothing if it can go on from the saved results.
function Get-FreshReason($Store, $sums) {
  $old = Read-Sums $Store; if (!$old) { return 'there are no results of a good build' }
  $changed = @(Compare-Sums $old $sums | Where-Object { $n = $_; $Deep | Where-Object { $n.StartsWith("$_/") } })
  if ($changed) { "$($changed.Count) files changed that nearly everything is built on, such as $($changed[0])" }
}

# Whether a good build was made from just these files.
function Test-SameSums($Store, $sums) { $old = Read-Sums $Store; [bool]$old -and !@(Compare-Sums $old $sums) }

function Copy-Results($from, $to) {
  $null = robocopy $from $to /MIR /MT:8 /R:2 /W:1 /XF built-from.txt /NFL /NDL /NJH /NJS /NP
  if ($LASTEXITCODE -ge 8) { throw "the results in $from could not be copied" }
  $global:LASTEXITCODE = 0
}

# The last good results take the place of whatever is there.
function Restore-Results($Store) {
  if (Test-Path "$Store-good\built-from.txt") { Copy-Results "$Store-good" $Store } elseif (Test-Path $Store) { Remove-Item $Store -Recurse -Force }
  Remove-Item "$Store-busy" -ErrorAction SilentlyContinue
}

# Before a build. One that was cut off left results that nobody can trust.
function Start-Results($Store, [bool]$Fresh) {
  if (!$Fresh -and (Test-Path "$Store-busy")) { Restore-Results $Store }
  $null = New-Item "$Store-busy" -ItemType File -Force
  if ($Fresh -and (Test-Path $Store)) { Remove-Item $Store -Recurse -Force }
}

# After a good build. The copy of the one before goes only when the new copy is whole.
function Save-Results($Store, $sums) {
  Copy-Results $Store "$Store-next"
  [IO.File]::WriteAllLines("$Store-next\built-from.txt", [string[]]($sums.Keys | Sort-Object | ForEach-Object { "$($sums[$_]) $_" }))
  if (Test-Path "$Store-good") { Remove-Item "$Store-good" -Recurse -Force }
  Rename-Item "$Store-next" (Split-Path "$Store-good" -Leaf)
  Remove-Item "$Store-busy" -ErrorAction SilentlyContinue
}

# What uses the memory, the largest first. $what: 'WorkingSet64' for RAM, 'PrivateMemorySize64' for RAM and swap.
function Get-MemoryUsers($what = 'WorkingSet64') {
  $all = Get-Process | Group-Object ProcessName | ForEach-Object { [pscustomobject]@{ Name = $_.Name; MB = [int](($_.Group | Measure-Object $what -Sum).Sum / 1MB) } }
  $words = foreach ($p in $all | Sort-Object MB -Descending | Select-Object -First 6) {
    $name = switch ($p.Name) {
      'blood' { 'this build' }
      'Memory Compression' { 'packed memory of all programs' }
      { $_ -like 'vmmem*' } { $run = @(wsl --list --running --quiet 2>$null | ForEach-Object { $_.Replace("$([char]0)", '').Trim() } | Where-Object { $_ }); "Linux ($($run -join ', '))" }
      default { $p.Name }
    }
    "$name $($p.MB) MB"
  }
  $words -join ', '
}
