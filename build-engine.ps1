# Builds the engine inside a hard memory limit, at low priority. If the compiler needs more
# than the limit, the build fails. It also stops itself when the rest of the PC runs short.
param([int]$LimitMB = 18000, [int]$RamMB = 8000, [int]$Jobs = 2,
  [int]$MinRamMB = 1200, [int]$MinTotalMB = 4000, [string]$Process = 'blood')
$ErrorActionPreference = 'Stop'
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
[Cap]::Self($LimitMB)
$env:BLOOD_JOBS = "$Jobs"; $env:BLOOD_THREADS = "$Jobs"
Set-Location "$PSScriptRoot\engine"
$t = Get-Date
$build = Start-Process cmd -ArgumentList '/c ..\.tools\env.cmd 21 blood build app.main --dev -o out/blood-browser.exe' -NoNewWindow -PassThru
$null = $build.Handle
$low = 0; $n = 0; $held = @{}
function Stop-Build($why) {
  "STOPPED to protect the PC: $why; build peak $([Cap]::PeakMB()) MB"
  [Environment]::Exit(3) # closing the job ends every process of the build
}
while (!$build.WaitForExit(1000)) {
  foreach ($p in Get-Process $Process -ErrorAction SilentlyContinue) {
    if (!$held[$p.Id]) { $held[$p.Id] = $true; $e = [Cap]::Ram($p.Handle, $RamMB); if ($e) { Stop-Build "could not limit RAM: $e" } else { "RAM limit of $RamMB MB set on $($p.Name) $($p.Id)" } }
  }
  $o = Get-CimInstance Win32_OperatingSystem
  $ram = [int]($o.FreePhysicalMemory / 1024); $commit = [int]($o.FreeVirtualMemory / 1024)
  if ($n % 30 -eq 0) { "$(Get-Date -f HH:mm:ss) build peak $([Cap]::PeakMB()) MB; PC has $ram MB RAM and $commit MB in total left" }
  # A graphics driver reset during an earlier, unlimited build came minutes before a blue screen.
  if ($n++ % 5 -eq 4 -and (Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'nvlddmkm', 'Display'; StartTime = $t } -MaxEvents 1 -ErrorAction SilentlyContinue)) { Stop-Build 'the graphics driver reported a problem' }
  if ($ram -lt $MinRamMB -or $commit -lt $MinTotalMB) { $low++ } else { $low = 0 }
  if ($low -ge 4) { Stop-Build "only $ram MB RAM and $commit MB in total left" }
}
$code = $build.ExitCode
"exit $code after $([int]((Get-Date) - $t).TotalSeconds) s, peak $([Cap]::PeakMB()) MB of $LimitMB MB"
exit $code
