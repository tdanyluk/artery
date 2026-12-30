# Sends mouse and key messages to one window and takes pictures of it.
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref P p);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
  public struct P { public int X, Y; } public struct R { public int L, T, Ri, B; }
  static IntPtr L(int x, int y) { return (IntPtr)(((y & 0xffff) << 16) | (x & 0xffff)); }
  static double S(IntPtr h) { return GetDpiForWindow(h) / 96.0; }
  public static void Click(IntPtr h, double x, double y) { int a=(int)(x*S(h)), b=(int)(y*S(h));
    PostMessageW(h,0x200,IntPtr.Zero,L(a,b)); PostMessageW(h,0x201,(IntPtr)1,L(a,b)); System.Threading.Thread.Sleep(60); PostMessageW(h,0x202,IntPtr.Zero,L(a,b)); }
  public static void Wheel(IntPtr h, double x, double y, int d) { P p; p.X=(int)(x*S(h)); p.Y=(int)(y*S(h)); ClientToScreen(h, ref p); PostMessageW(h,0x20A,(IntPtr)(d<<16),L(p.X,p.Y)); }
  public static void Type(IntPtr h, string s) { foreach (char c in s) { PostMessageW(h,0x102,(IntPtr)c,(IntPtr)1); System.Threading.Thread.Sleep(15); } }
  public static void Key(IntPtr h, int vk) { PostMessageW(h,0x100,(IntPtr)vk,(IntPtr)1); PostMessageW(h,0x101,(IntPtr)vk,(IntPtr)unchecked((int)0xC0000001)); }
  // How many different pictures per second the window shows at one point, and how often we looked.
  public static string Rate(IntPtr h, double x, double y, int ms) { int a=(int)(x*S(h)), b=(int)(y*S(h)), looks=0, changes=0, last=0; var sw=System.Diagnostics.Stopwatch.StartNew();
    using (var bmp = new Bitmap(a+1, b+1)) while (sw.ElapsedMilliseconds < ms) { using (var g = Graphics.FromImage(bmp)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
      int c = bmp.GetPixel(a, b).ToArgb(); looks++; if (c != last) changes++; last = c; }
    double s = sw.Elapsed.TotalSeconds; return (changes/s).ToString("0") + " pictures/s (looked " + (looks/s).ToString("0") + " times/s)"; }
  public static void Shot(IntPtr h, string path) { R r; GetClientRect(h, out r); using (var b = new Bitmap(r.Ri, r.B)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); } b.Save(path); } }
}
'@
[void][W]::SetThreadDpiAwarenessContext([IntPtr]-4)
