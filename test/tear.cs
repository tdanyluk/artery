// Films a window while any page scrolls, and finds strips that moved by another distance than the rest: torn pictures. win.ps1 compiles it.
public static class Tear {
  const int Cols = 48, Band = 28;
  class Look { public long Ms; public int[] Rows; public int H; public Bitmap Pic; }
  static volatile bool on; static Thread eye; static List<Look> looks = new List<Look>();
  // The part of the window that is looked at, in the window's own units: without the bars, and without the page's sides if need be.
  public static double Left = 250, Right = 850, Top = 90, Bottom = 780;

  public static void Start(IntPtr h) { looks.Clear(); on = true; eye = new Thread(() => { W.SetThreadDpiAwarenessContext((IntPtr)(-4)); var sw = System.Diagnostics.Stopwatch.StartNew();
    while (on) { var l = Take(h); l.Ms = sw.ElapsedMilliseconds; looks.Add(l); } }); eye.Start(); }
  public static void Stop() { on = false; eye.Join(); }

  // Each row of the picture as `Cols` mean brightnesses.
  static Look Take(IntPtr h) { W.R r; W.GetClientRect(h, out r); double s = W.GetDpiForWindow(h) / 96.0; var b = new Bitmap(r.Ri, r.B, PixelFormat.Format32bppArgb);
    using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); W.PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
    int x0 = (int)(Left * s), wide = (int)((Right - Left) * s) / Cols, y0 = (int)(Top * s), high = Math.Min(r.B, (int)(Bottom * s)) - y0; var l = new Look { H = high, Rows = new int[high * Cols], Pic = b };
    var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb); var px = new int[b.Width * b.Height]; Marshal.Copy(d.Scan0, px, 0, px.Length); b.UnlockBits(d);
    for (int y = 0; y < high; y++) for (int c = 0; c < Cols; c++) { int sum = 0, at = (y0 + y) * b.Width + x0 + c * wide; for (int x = 0; x < wide; x++) { int p = px[at + x]; sum += (p & 255) + 2 * (p >> 8 & 255) + (p >> 16 & 255); } l.Rows[y * Cols + c] = sum / (4 * wide); }
    return l; }

  // How badly the strip at `y` of `b` fits what `a` shows `by` rows further down. -1: not in `a`.
  static long Differs(Look a, Look b, int y, int by, long limit) { if (y + by < 0 || y + by + Band > a.H) return -1; long n = 0;
    for (int i = 0; i < Band && n < limit; i++) for (int c = 0; c < Cols; c++) n += Math.Abs(a.Rows[(y + by + i) * Cols + c] - b.Rows[(y + i) * Cols + c]); return n; }
  static int Lively(Look b, int y) { int rows = 0; for (int i = 1; i < Band; i++) { int n = 0; for (int c = 0; c < Cols; c++) n += Math.Abs(b.Rows[(y + i) * Cols + c] - b.Rows[(y + i - 1) * Cols + c]); if (n > 6 * Cols) rows++; } return rows; }

  // Pairs of pictures with at least two strips that moved differently from most; those are saved as `saveTo`-1a.png, -1b.png …
  public static string Report(string saveTo) { int torn = 0, pairs = 0, saved = 0; long gap = 0; var worst = ""; var steps = new List<int>();
    for (int i = 1; i < looks.Count; i++) { Look a = looks[i - 1], b = looks[i]; gap = Math.Max(gap, b.Ms - a.Ms); var found = new List<int[]>();
      System.Threading.Tasks.Parallel.For(0, b.H / Band, k => { int y = k * Band; if (Lively(b, y) < 6) return; long best = long.MaxValue; int by = 0;
        for (int m = -b.H; m < b.H; m++) { var n = Differs(a, b, y, m, best); if (n >= 0 && n < best) { best = n; by = m; } }
        if (best < 5L * Band * Cols) lock (found) found.Add(new[] { y, by, (int)best }); });
      if (found.Count < 4) continue; pairs++;
      int most = found.GroupBy(f => f[1]).OrderByDescending(g => g.Count()).First().Key; steps.Add(most);
      // A strip that stands still belongs to a header. One that fits nearly as well where the others are is no proof.
      var off = found.Where(f => Math.Abs(f[1] - most) > 1 && f[1] != 0).Where(f => { var n = Differs(a, b, f[0], most, long.MaxValue); return n > 3L * f[2] + 4L * Band * Cols; }).ToList();
      if (off.Count < 2) continue; torn++; if (worst == "") worst = string.Join(" ", off.OrderBy(f => f[0]).Select(f => f[0] + ":" + (f[1] - most)));
      if (saved < 4) { saved++; a.Pic.Save(saveTo + "-" + saved + "a.png"); b.Pic.Save(saveTo + "-" + saved + "b.png"); } }
    var ms = looks.Count < 2 ? 0 : (looks[looks.Count - 1].Ms - looks[0].Ms) / (looks.Count - 1); foreach (var l in looks) l.Pic.Dispose();
    return torn + " of " + pairs + " torn" + (worst == "" ? "" : " (first: " + worst + ")") + ", " + steps.Count(x => x != 0) + " moving, " + looks.Count + " looks, one every " + ms + " ms, longest gap " + gap; }
}
