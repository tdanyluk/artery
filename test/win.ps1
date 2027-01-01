if (!$env:ARTERY_SHOWN) { $env:ARTERY_ASIDE = '1' } # the windows stay beside the screen; set ARTERY_SHOWN to 1 to watch
$env:ARTERY_ICON = "$PSScriptRoot\test.ico" # a red D, so test windows can be told from your own
# Sends mouse and key messages to one window and takes pictures of it.
# `$MoreCode`: C# that goes with it, for the tests that need more.
# With ARTERY_LINUX set the same tests steer the Linux version instead (linux\win.ps1).
$Code = @'
using System; using System.Collections.Generic; using System.Drawing; using System.Drawing.Imaging; using System.Linq; using System.Threading; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref P p);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool EnableWindow(IntPtr h, bool on);
  [DllImport("user32.dll", EntryPoint="IsIconic")] public static extern bool Hidden(IntPtr h);
  public struct P { public int X, Y; } public struct R { public int L, T, Ri, B; }
  static IntPtr L(int x, int y) { return (IntPtr)(((y & 0xffff) << 16) | (x & 0xffff)); }
  static double S(IntPtr h) { return GetDpiForWindow(h) / 96.0; }
  // Press and release go out together: if the PC's own pointer crosses the window in between, the page sees a drag.
  public static void Click(IntPtr h, double x, double y) { int a=(int)(x*S(h)), b=(int)(y*S(h));
    PostMessageW(h,0x200,IntPtr.Zero,L(a,b)); PostMessageW(h,0x201,(IntPtr)1,L(a,b)); PostMessageW(h,0x202,IntPtr.Zero,L(a,b)); System.Threading.Thread.Sleep(60); }
  public static void RightClick(IntPtr h, double x, double y) { int a=(int)(x*S(h)), b=(int)(y*S(h));
    PostMessageW(h,0x200,IntPtr.Zero,L(a,b)); PostMessageW(h,0x204,(IntPtr)2,L(a,b)); System.Threading.Thread.Sleep(60); PostMessageW(h,0x205,IntPtr.Zero,L(a,b)); }
  public static void Mouse(IntPtr h, uint m, double x, double y) { PostMessageW(h, m, (IntPtr)(m == 0x202 ? 0 : m == 0x201 ? 1 : held), L((int)(x*S(h)), (int)(y*S(h)))); if (m == 0x201) held = 1; if (m == 0x202) held = 0; } static int held;
  public static void Wheel(IntPtr h, double x, double y, int d) { P p; p.X=(int)(x*S(h)); p.Y=(int)(y*S(h)); ClientToScreen(h, ref p); PostMessageW(h,0x20A,(IntPtr)(d<<16),L(p.X,p.Y)); }
  public static void Type(IntPtr h, string s) { foreach (char c in s) { PostMessageW(h,0x102,(IntPtr)c,(IntPtr)1); System.Threading.Thread.Sleep(15); } }
  // Clicks, types and presses Enter in one go, as a busy window gets it.
  public static void Burst(IntPtr h, double x, double y, string s) { IntPtr at=L((int)(x*S(h)),(int)(y*S(h))); PostMessageW(h,0x200,IntPtr.Zero,at); PostMessageW(h,0x201,(IntPtr)1,at); PostMessageW(h,0x202,IntPtr.Zero,at); foreach (char c in s) PostMessageW(h,0x102,(IntPtr)c,(IntPtr)1); Key(h, 13); }
  // Chooses entry `i` of ours in the title bar's menu, counted from 0.
  public static void TitleMenu(IntPtr h, int i) { PostMessageW(h, 0x112, (IntPtr)(0x1000 + i * 0x10), IntPtr.Zero); }
  public static void Key(IntPtr h, int vk) { PostMessageW(h,0x100,(IntPtr)vk,(IntPtr)1); PostMessageW(h,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xC0000001)); }
  // How many different pictures per second the window shows at one point, and how often we looked.
  public static string Rate(IntPtr h, double x, double y, int ms) { int a=(int)(x*S(h)), b=(int)(y*S(h)), looks=0, changes=0, last=0; var sw=System.Diagnostics.Stopwatch.StartNew();
    using (var bmp = new Bitmap(a+1, b+1)) while (sw.ElapsedMilliseconds < ms) { using (var g = Graphics.FromImage(bmp)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
      int c = bmp.GetPixel(a, b).ToArgb(); looks++; if (c != last) changes++; last = c; }
    double s = sw.Elapsed.TotalSeconds; return (changes/s).ToString("0") + " pictures/s (looked " + (looks/s).ToString("0") + " times/s)"; }
  static volatile bool watching; static System.Threading.Thread watcher; static long looks, empty, longest; static string saveTo;
  // Looks at the page area again and again on a thread of its own, and counts how long it is all white or all black.
  public static void Watch(IntPtr h, string save) { watching = true; looks = empty = longest = 0; saveTo = save; watcher = new System.Threading.Thread(() => { SetThreadDpiAwarenessContext((IntPtr)(-4));
    var sw = System.Diagnostics.Stopwatch.StartNew(); long last = 0, since = -1;
    while (watching) { bool e = Empty(h); long now = sw.ElapsedMilliseconds; looks++;
      if (e) { if (since < 0) since = last; empty += now - last; if (now - since > longest) longest = now - since; } else since = -1;
      last = now; } }); watcher.Start(); }
  public static string Watched() { watching = false; watcher.Join(); return "empty for " + empty + " ms in all, at most " + longest + " ms at a time (" + looks + " looks)"; }
  public static long Empties { get { return empty; } }
  static bool Empty(IntPtr h) { R r; GetClientRect(h, out r); if (r.Ri < 50 || r.B < 200) return false; int top = (int)(100*S(h)), foot = (int)(34*S(h)), white = 0, black = 0, n = 0;
    using (var b = new Bitmap(r.Ri, r.B)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
      for (int y = top; y < r.B - foot; y += 23) for (int x = 20; x < r.Ri - 20; x += 41) { var c = b.GetPixel(x, y); n++; if (c.R > 250 && c.G > 250 && c.B > 250) white++; if (c.R < 48 && c.G < 48 && c.B < 48) black++; }
      bool e = white > n * 0.98 || black > n * 0.9; if (e && saveTo != "") { b.Save(saveTo); saveTo = ""; } return e; } }
  // The colour at one point of the window, as "r,g,b".
  public static string Color(IntPtr h, double x, double y) { int a=(int)(x*S(h)), b=(int)(y*S(h)); using (var bmp = new Bitmap(a+1, b+1)) { using (var g = Graphics.FromImage(bmp)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
    var c = bmp.GetPixel(a, b); return c.R + "," + c.G + "," + c.B; } }
  public static void Shot(IntPtr h, string path) { System.IO.Directory.CreateDirectory(System.IO.Path.GetDirectoryName(System.IO.Path.GetFullPath(path))); R r; GetClientRect(h, out r); using (var b = new Bitmap(r.Ri, r.B)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); } b.Save(path); } }
}
'@
# The window under test with its engine and their helpers; which of them are still there; and the end of one.
function Get-Family { $all = @(Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId, Name, WorkingSetSize); $ids = @($app.Id)
  for ($i = 0; $i -lt 3; $i++) { $ids = @($ids + ($all | Where-Object { $ids -contains $_.ParentProcessId }).ProcessId | Where-Object { $_ } | Select-Object -Unique) }
  $all | Where-Object { $ids -contains $_.ProcessId } | ForEach-Object { [pscustomobject]@{ Id = $_.ProcessId; Parent = $_.ParentProcessId; Name = $_.Name -replace '\.exe$'; MB = [int]($_.WorkingSetSize / 1MB) } } }
function Find-Left($ids) { @(Get-Process -Id $ids -ErrorAction SilentlyContinue).Id }
function Stop-One($id) { Stop-Process -Id $id -Force }
# Private windows that the window under test opened. They outlive it.
function Find-Private { @((Get-CimInstance Win32_Process -Filter "Name='Artery.exe'" | Where-Object { $_.ParentProcessId -eq $app.Id -and $_.CommandLine -like '*--private*' }).ProcessId | Where-Object { $_ }) }
function Stop-Private($ids) { Stop-Process -Id $ids -Force -ErrorAction SilentlyContinue }
if ($env:ARTERY_LINUX) { . "$PSScriptRoot\..\linux\win.ps1"; $Code = (Use-Linux $Code) + $Far; $MoreCode = $MoreCode -replace '(?s)public static class Keys2 \{.*?\n\}', '' }
Add-Type -ReferencedAssemblies System.Drawing, System.Core, System ($Code + $MoreCode)
[void][W]::SetThreadDpiAwarenessContext([IntPtr]-4)
# For the tests: start `$Exe`, wait for a window title. They count failures in `$script:fails`.
function Start-App($page) { $script:app = if ($page) { Start-Process $Exe -ArgumentList $page -PassThru } else { Start-Process $Exe -PassThru }
  for ($i = 0; $i -lt 60; $i++) { $script:app.Refresh(); if ($script:app.MainWindowHandle -ne 0) { break }; Start-Sleep -Milliseconds 100 }; $script:h = $script:app.MainWindowHandle
  # Your own mouse passing over a test window would spoil its clicks. What the tests post still arrives.
  $null = [W]::EnableWindow($script:h, $false) }
function Wait-Title($what, $like, $seconds = 6) { $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalSeconds -lt $seconds) { $app.Refresh(); if ($app.MainWindowTitle -like $like) { "PASS $what ($($sw.ElapsedMilliseconds) ms)"; return }; Start-Sleep -Milliseconds 40 }
  $script:fails++; "FAIL ${what}: the title is '$($app.MainWindowTitle)'" }
