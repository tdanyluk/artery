# Runs a test on a desktop of its own, which nobody sees: nothing there can take the focus from whoever uses the PC.
# usage: apart.ps1 test\marks.ps1 [-Out file] [-Seconds 180] [-Words '-Exe ... -Shots ...']
param([Parameter(Mandatory)][string]$Test, [string]$Words = '', [string]$Out = "$env:TEMP\artery-apart-$PID.txt", [int]$Seconds = 180)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.ComponentModel; using System.Runtime.InteropServices;
public static class Apart {
  [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct S { public int cb; public string a, desktop, title; public int x, y, w, h, cw, ch, fill, flags; public short show, cb2; public IntPtr r, i, o, e; }
  [StructLayout(LayoutKind.Sequential)] struct P { public IntPtr process, thread; public int pid, tid; }
  [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr CreateDesktopW(string name, IntPtr d, IntPtr m, int flags, uint access, ref A s);
  [StructLayout(LayoutKind.Sequential)] struct A { public int size; public IntPtr rights; public int inherit; }
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool ConvertStringSecurityDescriptorToSecurityDescriptorW(string text, int version, out IntPtr rights, IntPtr size);
  // Artery's process for sound and video has few rights, and has to be let in like the others.
  const string Everyone = "D:(A;;GA;;;WD)(A;;GA;;;RC)(A;;GA;;;AC)(A;;GA;;;S-1-15-2-2)S:(ML;;NW;;;LW)";
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool CreateProcessW(string app, System.Text.StringBuilder line, IntPtr a, IntPtr b, bool inherit, uint flags, IntPtr env, string dir, ref S s, out P p);
  [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr h, int ms); [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr h, out int code); [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr h, int code);
  // Its exit code, or 124 when the time was up.
  public static int Run(string line, int ms) {
    var who = new A(); who.size = Marshal.SizeOf(who);
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(Everyone, 1, out who.rights, IntPtr.Zero)) throw new Win32Exception();
    if (CreateDesktopW("artery-tests", IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, ref who) == IntPtr.Zero) throw new Win32Exception();
    var s = new S { desktop = "winsta0\\artery-tests" }; s.cb = Marshal.SizeOf(s); P p; int code;
    if (!CreateProcessW(null, new System.Text.StringBuilder(line), IntPtr.Zero, IntPtr.Zero, false, 0x08000000, IntPtr.Zero, null, ref s, out p)) throw new Win32Exception();
    if (WaitForSingleObject(p.process, ms) != 0) { TerminateProcess(p.process, 124); return 124; }
    GetExitCodeProcess(p.process, out code); return code; } }
'@
$run = "& '$((Resolve-Path $Test).Path)' $Words *> '$Out'; exit `$LASTEXITCODE"
$code = [Apart]::Run("powershell -NoProfile -ExecutionPolicy Bypass -EncodedCommand $([Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($run)))", $Seconds * 1000)
Get-Content $Out; exit $code
