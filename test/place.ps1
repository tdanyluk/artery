# The window starts at about two thirds of the screen, in its middle, and a second one doesn't cover the first.
# It needs windows that aren't put aside, so it only runs on the desktop that nobody sees: apart.ps1 -Test test\place.ps1
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots")
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Place { public struct R { public int L, T, Ri, B; } struct M { public int size; public R all, work; public int flags; }
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] static extern IntPtr MonitorFromWindow(IntPtr h, int how); [DllImport("user32.dll")] static extern bool GetMonitorInfoW(IntPtr m, ref M i);
  [DllImport("user32.dll")] static extern IntPtr GetThreadDesktop(uint t); [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId(); [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern bool GetUserObjectInformationW(IntPtr h, int what, StringBuilder s, int n, IntPtr need);
  public static string Desktop() { var s = new StringBuilder(100); GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), 2, s, 200, IntPtr.Zero); return s.ToString(); }
  public static R Of(IntPtr h) { R r; GetWindowRect(h, out r); return r; }
  public static R Room(IntPtr h) { var i = new M(); i.size = 40; GetMonitorInfoW(MonitorFromWindow(h, 1), ref i); return i.work; } }
'@
if ([Place]::Desktop() -ne 'artery-tests') { 'SKIPPED: it opens windows on the screen. Run it with apart.ps1.'; exit 0 }
$env:ARTERY_SHOWN = '1'; $env:ARTERY_ASIDE = $null; . "$PSScriptRoot\win.ps1"
$dir = "$env:TEMP\artery-place"; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $dir
[IO.File]::WriteAllText("$dir\settings.json", '{}'); $env:ARTERY_SETTINGS = "$dir\settings.json"; $script:fails = 0; $apps = @()
function Check($name, $ok, $why) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $name ($why)" }
function Near($a, $b, $by) { [Math]::Abs($a - $b) -le $by }
try {
  Start-App '--private about:blank'; $apps += $app; $null = [W]::SetThreadDpiAwarenessContext([IntPtr]-4)
  $r = [Place]::Of($h); $m = [Place]::Room($h); $w = $r.Ri - $r.L; $t = $r.B - $r.T; $mw = $m.Ri - $m.L; $mt = $m.B - $m.T
  Check 'about two thirds of the screen' ((Near ($w / $mw) 0.667 0.04) -and (Near ($t / $mt) 0.667 0.07)) "$w x $t of $mw x $mt"
  Check 'in its middle' ((Near ($r.L - $m.L) ($m.Ri - $r.Ri) 4) -and (Near ($r.T - $m.T) ($m.B - $r.B) 4)) "$($r.L), $($r.T)"
  Start-Sleep -Milliseconds 800; [W]::Shot($h, "$Shots\place.png")
  Start-App '--private about:blank'; $apps += $app; $s = [Place]::Of($h)
  Check 'the next one is a bit lower and further right' ($s.L -gt $r.L + 15 -and $s.T -gt $r.T + 15 -and $s.Ri -le $m.Ri -and $s.B -le $m.B) "$($s.L), $($s.T)"
} finally { foreach ($a in $apps) { if (!$a.HasExited) { Stop-Process -Id $a.Id -Force } }; Start-Sleep 1; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails
