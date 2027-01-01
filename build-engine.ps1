# Builds the engine at low priority without starving the PC, whatever its size. The build may use all RAM
# but the last $KeepFreeMB, and what doesn't fit goes to the swap file. The RAM it may hold is worked out again
# every few seconds, so it shrinks when other programs need more. It pauses when free RAM still falls below
# $PauseRamMB, and also when swap or disk space run out or the graphics
# driver has a problem. It is never ended from here: a pause that lasts writes a line with ASK into the output.
# -Compiler 21f is the unchanged compiler 21 with a memory allocator whose threads don't wait for each other
# and with a higher type limit, which the engine needs (compiler\helper.c, made by compiler\make.cmd).
# -Compiler 21 is the unchanged one: it refuses this engine.
# -Db is where the compiler keeps its results, so that a small change needs only a small rebuild. An empty folder
# makes a full build. Never run `blood check` with the same folder: the next build would take many times longer.
# -Fresh starts from nothing. It also does so by itself after changes at the very bottom: build-results.ps1. Before such a long
# build it checks the code in another folder, so that a mistake shows early. Only a good build replaces the saved results.
# -Remember takes the results and sources that are there now as those of a good build. -Tool: what to start instead of the compiler, for tests.
# -Attach watches a build that already runs (the number of its cmd.exe), -Instead freezes the watcher it had until the build ends.
# -Linux writes the Linux code instead (linux\engine.cmd, with results in a folder of its own); see BUILD.md.
# -Test runs engine tests with the same care, such as -Test 'pkg/paint -k picture': they compile as much as a build, and one
# without limits came before the blue screen of 2027-01-01. test-engine.cmd does that.
# -RamMB and -LimitMB set fixed limits instead. -Show only prints the limits.
param([int]$LimitMB = 0, [int]$RamMB = 0, [int]$Jobs = 0, [int]$KeepFreeMB = 2000, [switch]$Show,
  [int]$PauseRamMB = 1700, [int]$ResumeRamMB = 2600, [int]$NeedRamMB = 800, [int]$MinTotalMB = 1300, [int]$MinDiskGB = 6, [int]$Every = 30, [string]$Process = 'blood', [switch]$Dev, [string]$Compiler = '21f', [string]$Db = '../.work/db2', [int]$Attach = 0, [int]$Instead = 0, [switch]$Linux, [string]$Test = '', [switch]$Fresh, [switch]$Remember, [string]$Tool = '', [int]$TellSec = 120)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\build-results.ps1"
Add-Type @'
using System; using System.ComponentModel; using System.Runtime.InteropServices;
public static class Cap {
  [StructLayout(LayoutKind.Sequential)] struct Basic { public long PT, JT; public uint Flags; public UIntPtr Min, Max; public uint Active; public UIntPtr Affinity; public uint Priority, Sched; }
  [StructLayout(LayoutKind.Sequential)] struct Ext { public Basic B; public ulong a,b,c,d,e,f; public UIntPtr ProcMem, JobMem, PeakProc, PeakJob; }
  [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr CreateJobObjectW(IntPtr a, IntPtr n);
  [DllImport("kernel32.dll", SetLastError=true)] static extern bool SetInformationJobObject(IntPtr j, int c, ref Ext i, int n);
  [DllImport("kernel32.dll", SetLastError=true)] static extern bool QueryInformationJobObject(IntPtr j, int c, ref Ext i, int n, IntPtr r);
  [DllImport("kernel32.dll", SetLastError=true)] static extern bool AssignProcessToJobObject(IntPtr j, IntPtr p);
  [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
  [DllImport("kernel32.dll", SetLastError=true)] static extern bool SetProcessWorkingSetSizeEx(IntPtr p, UIntPtr min, UIntPtr max, uint f);
  // Most RAM one process may hold; the rest of its memory goes to the swap file.
  public static string Ram(IntPtr p, long mb) { return SetProcessWorkingSetSizeEx(p, (UIntPtr)1048576, (UIntPtr)(ulong)(mb * 1048576), 2 | 4) ? "" : new Win32Exception().Message; }
  [DllImport("ntdll.dll")] static extern int NtSuspendProcess(IntPtr p);
  [DllImport("ntdll.dll")] static extern int NtResumeProcess(IntPtr p);
  [DllImport("psapi.dll")] static extern bool EmptyWorkingSet(IntPtr p);
  // Pausing also hands the process's RAM back; Windows writes it to the swap file meanwhile.
  public static void Pause(IntPtr p) { NtSuspendProcess(p); EmptyWorkingSet(p); }
  [StructLayout(LayoutKind.Sequential)] struct Mem { public uint Size, Load; public ulong Ram, FreeRam, Total, FreeTotal, V, FreeV, X; }
  [DllImport("kernel32.dll")] static extern bool GlobalMemoryStatusEx(ref Mem m);
  // Free RAM and free RAM plus swap, in MB. Much quicker than asking WMI.
  public static int[] Free() { var m = new Mem(); m.Size = (uint)Marshal.SizeOf(m); GlobalMemoryStatusEx(ref m); return new[] { (int)(m.FreeRam / 1048576), (int)(m.FreeTotal / 1048576) }; }
  // Waits, but no longer than until free RAM falls below this.
  public static void Watch(int ms, int below) { for (int i = 0; i < ms; i += 40) { if (Free()[0] < below) return; System.Threading.Thread.Sleep(40); } }
  public static void Freeze(IntPtr p) { NtSuspendProcess(p); }
  public static void Resume(IntPtr p) { NtResumeProcess(p); }
  static IntPtr job;
  public static void Self(long mb) {
    job = CreateJobObjectW(IntPtr.Zero, IntPtr.Zero); if (job == IntPtr.Zero) throw new Win32Exception();
    var x = new Ext(); x.B.Flags = 0x200 | 0x20 | 0x2000; x.B.Priority = 0x4000; x.JobMem = (UIntPtr)(ulong)(mb * 1048576);
    if (!SetInformationJobObject(job, 9, ref x, Marshal.SizeOf(x))) throw new Win32Exception();
    if (!AssignProcessToJobObject(job, GetCurrentProcess())) throw new Win32Exception();
  }
  public static long PeakMB() { var x = new Ext(); QueryInformationJobObject(job, 9, ref x, Marshal.SizeOf(x), IntPtr.Zero); return (long)((ulong)x.PeakJob / 1048576); }
}
'@
$o = Get-CimInstance Win32_OperatingSystem
$free = [int]($o.FreePhysicalMemory / 1024); $total = [int]($o.FreeVirtualMemory / 1024)
if (!$LimitMB) { $LimitMB = $total - $MinTotalMB }
# Aim a little above the RAM to keep, so that the pause is for sudden needs of other programs.
$aim = $KeepFreeMB + 300
function Get-RamCap($held, $free) { if ($RamMB) { $RamMB } else { [Math]::Max(1000, $held + $free - $aim) } }
"PC: $([int]($o.TotalVisibleMemorySize / 1024)) MB RAM, $([int]($o.TotalVirtualMemorySize / 1024)) MB with swap. The build may use $(Get-RamCap 0 $free) MB of RAM now and $LimitMB MB with swap."
if ($LimitMB -lt 18500 -and !$Dev -and !$Test) { 'A full build needed 18400 MB last time: close something, or allow a larger swap file, if this one runs out.' }
if ($Show) { exit 0 }
if (!$Attach) { [Cap]::Self($LimitMB) }
$env:PERF_HEAP = 'nt'; $env:BLOOD_QUERY_PROFILE = '1' # the helper's quick allocator, and numbers for progress.ps1
if ($Jobs) { $env:BLOOD_JOBS = "$Jobs"; $env:BLOOD_THREADS = "$Jobs" } # 0: as many workers as the compiler wants
Set-Location "$PSScriptRoot\engine"
if ($Linux) { $Db = '../.work/db-linux' } # as in linux\engine.cmd
$keeps = $Db -and !$Attach -and !$Test
if ($keeps) { $store = [IO.Path]::GetFullPath("$PSScriptRoot\engine\$Db"); $sums = Get-Sums . }
if ($Remember) { Save-Results $store $sums; "kept the results of $($sums.Count) source files in $store-good"; exit 0 }
if ($keeps) {
  $reason = if ($Fresh) { 'you asked for it' } else { Get-FreshReason $store $sums }
  if ($reason) { "Starting from nothing, because $reason." }
}
$t = Get-Date
$kind = if ($Test) { 'test' } elseif ($Linux) { 'linux' } elseif ($Dev) { 'dev' } else { 'full' }
$run = if ($Linux) { '..\linux\engine.cmd' } else { '' }
$mode = if ($Dev) { ' --dev' } else { '' } # --dev compiles sooner, but pages run about ten times slower
$dbFlag = if ($Db) { " --db $Db" } else { '' } # no spaces in it: env.cmd passes the words on one by one
$words = if ($Test) { "test $Test" } else { "build app.main$mode -o out/blood-browser.exe --self-profile" }
$real = !$Tool; if ($real) { $Tool = "..\.tools\env.cmd $Compiler blood" }
$checkLog = "$PSScriptRoot\.work\check.log"
# The check before a long build, or the build. The check's output goes to a file of its own.
function Start-Step($step) {
  if ($step -eq 'check') { return Start-Process cmd -ArgumentList "/c $Tool check pkg/app > `"$checkLog`" 2>&1" -NoNewWindow -PassThru }
  if ($keeps) { Start-Results $store ([bool]$reason) }
  Start-Process cmd -ArgumentList "/c $(if ($run) { $run } else { "$Tool$(if (!$Test) { $dbFlag }) $words" })" -NoNewWindow -PassThru
}
# The same files need no second check when Windows' or Linux' build of them was good.
$known = $keeps -and $reason -and ('db2', 'db-linux' | Where-Object { Test-SameSums "$PSScriptRoot\.work\$_" $sums })
$steps = if ($keeps -and $reason -and !$known) { 'check', 'build' } else { , 'build' }
$n = 0; $held = @{}; $lowRam = [int]::MaxValue; $lowAt = ''; $ram = $free; $capNow = Get-RamCap 0 $free
$paused = @(); $why = ''; $asked = $false; $since = $null; $pauses = 0; $pausedSec = 0
$goOn = "$PSScriptRoot\.work\build-continue"; Remove-Item $goOn -ErrorAction SilentlyContinue
# Only this project's own compiler, never another program of the same name, and none that has just ended (no handle).
$home21 = if ($real) { "$PSScriptRoot\.tools\$(if ($Compiler -match '^21') { 'b21' })*" } else { "$(Split-Path $Tool)\*" }
function Get-Build { Get-Process $Process -ErrorAction SilentlyContinue | Where-Object { $_.Handle -and $_.Path -like $home21 } }
# The build is never ended from here: closing it is up to the user. A paused build uses no processor and gives its RAM back.
function Suspend-Build($reason) { $script:paused = @(Get-Build); $paused | ForEach-Object { [Cap]::Pause($_.Handle) }; $script:why = $reason; $script:asked = $false; $script:since = Get-Date; $script:pauses++ }
function Resume-Build {
  $paused | ForEach-Object { if ($ram -le $ResumeRamMB) { $null = [Cap]::Ram($_.Handle, 1000); $held[$_.Id] = $script:capNow = 1000 }; [Cap]::Resume($_.Handle) }
  $script:paused = @(); $script:pausedSec += ((Get-Date) - $since).TotalSeconds
  if ($asked) { "$(Get-Date -f HH:mm:ss) goes on" }
}
# Pausing a build that may hold only about 1 GB gives little back, and reading that in again costs time: then only in need.
function Get-PauseAt { if ($capNow -le 1100) { $NeedRamMB } else { $PauseRamMB } }
# What is wrong now, or nothing.
function Get-Trouble {
  if ($commit -lt $MinTotalMB) { return 'swap' }
  if ($n % 10 -eq 0 -and (Get-PSDrive C).Free / 1GB -lt $MinDiskGB) { return 'disk' }
  # A graphics driver reset during an earlier, unlimited build came minutes before a blue screen.
  if ($n % 8 -eq 7 -and (Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'nvlddmkm', 'Display'; StartTime = $t } -MaxEvents 1 -ErrorAction SilentlyContinue)) { return 'graphics driver' }
  if ($ram -lt (Get-PauseAt)) { return 'RAM' }
}
function Test-Over {
  if (Test-Path $goOn) { Remove-Item $goOn; $script:t = Get-Date; return $true }
  switch ($why) {
    # Other programs may keep the RAM for good, so after a while the build goes on with little of it.
    'RAM' { $ram -gt $ResumeRamMB -or (((Get-Date) - $since).TotalSeconds -gt 90 -and $ram -gt $PauseRamMB + 100) -or ($capNow -le 1100 -and $ram -gt $NeedRamMB + 250) }
    'swap' { $commit -gt $MinTotalMB + 1500 }
    'disk' { (Get-PSDrive C).Free / 1GB -gt $MinDiskGB + 1 }
    default { $false }
  }
}
function Update-Caps {
  foreach ($p in @(Get-Build)) { if (!$held[$p.Id]) { $held[$p.Id] = Get-RamCap 0 $ram; $e = [Cap]::Ram($p.Handle, $held[$p.Id]); if ($e -and !$p.HasExited) { "could not limit RAM: $e" } } }
  if ($paused -or $RamMB -or ($n % 4 -ne 3 -and $ram -gt $ResumeRamMB + 500)) { return }
  # Several compilers at once share what there is: the biggest one gets what the others leave.
  $all = @(Get-Build | Sort-Object WorkingSet64 -Descending); if (!$all) { return }
  $sum = [int](($all | Measure-Object WorkingSet64 -Sum).Sum / 1MB); $big = $all[0]
  $cap = [Math]::Max(1000, (Get-RamCap $sum $ram) - ($sum - [int]($big.WorkingSet64 / 1MB)))
  if ([Math]::Abs($cap - $held[$big.Id]) -gt 150 -and ![Cap]::Ram($big.Handle, $cap)) { $held[$big.Id] = $script:capNow = $cap }
}
if ($Instead) { [Cap]::Freeze((Get-Process -Id $Instead).Handle) }
$begun = $t # $t moves on when the user lets the build go on after a driver problem
try { foreach ($step in $steps) {
if ($steps.Count -gt 1) { "$(Get-Date -f HH:mm:ss) step: $step" }
$build = if ($Attach) { Get-Process -Id $Attach } else { Start-Step $step }; $null = $build.Handle
while (!$build.WaitForExit(20)) {
  if ($paused) { Start-Sleep -Milliseconds 400 } else { [Cap]::Watch(400, (Get-PauseAt)) }
  $w = (@(Get-Build) | Measure-Object CPU -Sum).Sum; if ($w) { $lastWork = $w }
  $ram, $commit = [Cap]::Free()
  if ($ram -lt $lowRam) { $lowRam = $ram; $lowAt = Get-Date -f HH:mm:ss }
  Update-Caps
  if ($n % $Every -eq 0) { "$(Get-Date -f HH:mm:ss) work $([int]$w) s, $pauses pauses ($([int]$pausedSec) s); build peak $([Cap]::PeakMB()) MB, may hold $capNow MB of RAM; PC has $ram MB RAM and $commit MB in total left" }
  $n++
  if ($paused) {
    if (Test-Over) { Resume-Build }
    elseif (!$asked -and ($why -ne 'RAM' -or ((Get-Date) - $since).TotalSeconds -gt $TellSec)) { $asked = $true
      "$(Get-Date -f HH:mm:ss) ASK: the build is paused because of too little or a problem with: $why ($ram MB RAM and $commit MB in total left). It goes on by itself when that is over; to go on now, make the file $goOn" }
    # Said once in each pause.
    if (!$told -and ((Get-Date) - $since).TotalSeconds -gt $TellSec) { $told = $true
      "$(Get-Date -f HH:mm:ss) memory in use: $(Get-MemoryUsers $(if ($why -eq 'swap') { 'PrivateMemorySize64' } else { 'WorkingSet64' }))" }
  } else { $told = $false; $trouble = Get-Trouble; if ($trouble) { Suspend-Build $trouble } }
}
if ($build.ExitCode) { break }
} } finally { foreach ($p in $paused) { if ($p.Handle) { [Cap]::Resume($p.Handle) } } } # nothing may stay frozen when this script ends
$t = $begun
if ($Instead) { [Cap]::Resume((Get-Process -Id $Instead).Handle) }
$code = $build.ExitCode
if ($step -eq 'check' -and $code) { Get-Content $checkLog; "The code check found mistakes, so nothing was built. The saved results are as they were." }
elseif ($keeps -and $code) { Restore-Results $store; 'The build failed. The saved results are those of the last good one again.' }
elseif ($keeps) { Save-Results $store $sums }
if ($real -and $code -eq 0 -and $lastWork -and !$Attach -and !$Test) { "$(Get-Date -f 'yyyy-MM-dd HH:mm'),$kind,$([int]$lastWork),$([int]((Get-Date) - $t).TotalSeconds)" | Add-Content "$PSScriptRoot\.work\build-times.csv" }
"lowest free RAM $lowRam MB at $lowAt (pause below $PauseRamMB, resume above $ResumeRamMB)"
if ($real -and !$Attach) { "$(Get-Date -f 'yyyy-MM-dd HH:mm'),$kind,$code,$lowRam,$pauses,$([int]$pausedSec),$PauseRamMB,$ResumeRamMB" | Add-Content "$PSScriptRoot\.work\build-ram.csv" }
"exit $code after $([int]((Get-Date) - $t).TotalSeconds) s, peak $([Cap]::PeakMB()) MB of $LimitMB MB"
exit $code
