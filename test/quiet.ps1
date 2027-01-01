# A window that an agent opens comes up behind the others and takes no focus, and what the agent does there doesn't either.
# It has to be a real window on the screen, for three seconds: the ones beside the screen never take the focus anyway.
# It can take the focus from whoever uses the PC when it fails, so it only runs when it is told that nobody is there: -Away.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [switch]$Away)
if (!$Away) { 'SKIPPED: it opens a window on the screen. Run it with -Away when nobody uses the PC.'; exit 0 }
$ErrorActionPreference = 'Stop'
$was = $env:ARTERY_ASIDE; $env:ARTERY_SHOWN = '1'; . "$PSScriptRoot\win.ps1"; $env:ARTERY_ASIDE = $null
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public class Q { [StructLayout(LayoutKind.Sequential)] struct G { public int size, flags; public IntPtr active, focus, capture, menu, move, caret; public int l, t, r, b; }
  [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint t, ref G g); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h, uint what); [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  public static bool Active(IntPtr h) { var g = new G(); g.size = Marshal.SizeOf(g); uint p; GetGUIThreadInfo(GetWindowThreadProcessId(h, out p), ref g); return g.active != IntPtr.Zero; }
  public static int Above(IntPtr h) { int n = 0; for (var w = GetWindow(h, 3); w != IntPtr.Zero; w = GetWindow(w, 3)) if (IsWindowVisible(w)) n++; return n; } }
'@
$dir = "$env:TEMP\artery-quiet"; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue; $null = New-Item -ItemType Directory $dir
[IO.File]::WriteAllText("$dir\settings.json", '{}'); $env:ARTERY_SETTINGS = "$dir\settings.json"; $script:fails = 0
function Check($name, $ok) { if (!$ok) { $script:fails++ }; "$(if ($ok) { 'PASS' } else { 'FAIL' }) $name" }
$before = [Q]::GetForegroundWindow(); $taken = $false
try {
  Start-App '--agents about:blank'
  for ($i = 0; $i -lt 30; $i++) { if ([Q]::Active($h) -or [Q]::GetForegroundWindow() -eq $h) { $taken = $true }; Start-Sleep -Milliseconds 100 }
  Check 'an agent''s window takes no focus' (!$taken)
  Check "it comes up behind the others ($([Q]::Above($h)) above it)" ([Q]::Above($h) -gt 0)
} finally { if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; $env:ARTERY_ASIDE = $was; Start-Sleep 1; Remove-Item $dir -Recurse -ErrorAction SilentlyContinue }
"$script:fails failed"; exit $script:fails
