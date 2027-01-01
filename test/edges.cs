// Goes into the class that win.ps1 makes, for edges.ps1: looks at the window again and again while the page scrolls.
public static class Edges {
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hgt, uint f);
  // In pixels, without moving it or bringing it to the front.
  public static void Resize(IntPtr h, int w, int hgt) { SetWindowPos(h, IntPtr.Zero, 0, 0, w, hgt, 0x16); }
  static volatile bool on; static Thread thread; public static int Looks, Bad; public static Bitmap First;
  // A row that is black from `left` to `right` and lies within two rows of white is a line beside a video.
  public static void Start(IntPtr h, int w, int hgt, int top, int left, int right) { on = true; Looks = Bad = 0; First = null;
    thread = new Thread(() => { W.SetThreadDpiAwarenessContext((IntPtr)(-4)); while (on) { var bmp = new Bitmap(w, hgt, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(bmp)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
        bool bad = false; Looks++;
        for (int y = top; y < hgt - 60; y++) { int k = Kind(bmp, y, left, right);
          bool near = false; for (int d = 1; d <= 2 && k == 1; d++) near |= Kind(bmp, y - d, left, right) == 2 || Kind(bmp, y + d, left, right) == 2; bad |= near; }

        if (bad) { Bad++; if (First == null) { First = bmp; continue; } } bmp.Dispose(); } }); thread.Start(); }
  public static void Stop() { on = false; thread.Join(); }
  static int Kind(Bitmap b, int y, int left, int right) { bool black = true, white = true;
    for (int x = left; x < right && (black || white); x += 16) { var c = b.GetPixel(x, y); black &= c.R + c.G + c.B < 40; white &= c.R + c.G + c.B > 740; } return black ? 1 : white ? 2 : 0; }
}
