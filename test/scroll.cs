// Films a window that shows the /bands page of server.py, and reads from every picture where the page is. win.ps1 compiles it.
public static class Film {
  public class Look { public long Ms; public double At; public int Unread, Off, Rows, Boxes; public double BoxAt; }
  static volatile bool on; static Thread eye; public static List<Look> Looks = new List<Look>(); static string folder;
  static readonly int[] Level = { 30, 95, 165, 235 };

  public static void Start(IntPtr h, string saveTo) { Looks.Clear(); folder = saveTo; on = true; eye = new Thread(() => { W.SetThreadDpiAwarenessContext((IntPtr)(-4));
    var sw = System.Diagnostics.Stopwatch.StartNew(); int saved = 0;
    while (on) { using (var b = Take(h)) { var l = Read(b, W.GetDpiForWindow(h) / 96.0); l.Ms = sw.ElapsedMilliseconds; Looks.Add(l);
      if (folder != "" && saved < 6 && (l.Unread > 2 || l.Off > 2 || l.Boxes != 1)) b.Save(folder + "-" + saved++ + ".png"); } } }); eye.Start(); }
  public static void Stop() { on = false; eye.Join(); }

  static Bitmap Take(IntPtr h) { W.R r; W.GetClientRect(h, out r); var b = new Bitmap(r.Ri, r.B, PixelFormat.Format32bppArgb);
    using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); W.PrintWindow(h, dc, 3); g.ReleaseHdc(dc); } return b; }

  // Which of the four levels in each colour: 0 to 63, or -1 when it's none of them.
  static int Digit(int c) { int n = 0; for (int i = 0; i < 3; i++) { int v = c >> (16 - 8 * i) & 255, k = Array.FindIndex(Level, l => Math.Abs(l - v) < 26); if (k < 0) return -1; n |= k << (2 * i); } return n; }

  // `At`: how far the page is scrolled, going by most of the bands. `Off`: bands that belong elsewhere. `Boxes`: how often the side box is there.
  static Look Read(Bitmap b, double s) {
    var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb); var px = new int[b.Width * b.Height]; Marshal.Copy(d.Scan0, px, 0, px.Length); b.UnlockBits(d);
    Func<double, double, int> at = (x, y) => px[(int)(y * s) * b.Width + (int)(x * s)];
    double high = b.Height / s, wide = b.Width / s; var found = new List<double>(); var l = new Look();
    for (double y = Top + 40; y < high - 40; y += 8) { l.Rows++; int a = Digit(at(120, y)), c = Digit(at(160, y)); if (a < 0 || c < 0) l.Unread++; else found.Add((c * 64 + a) * 16 + 8 - (y - Top)); }
    if (found.Count == 0) { l.At = -1; return l; }
    var rows = found.ToArray(); found.Sort(); l.At = found[found.Count / 2];
    // Where the picture is rough two colours can mix into a third one, in a row by itself. What is torn is off by the same in rows that follow each other.
    for (int i = 1; i < rows.Length; i++) if (Math.Abs(rows[i] - l.At) > 20 && Math.Abs(rows[i] - rows[i - 1]) < 12) l.Off++;
    bool was = false; for (double y = Top + 40; y < high - 40; y += 4) { int c = at(wide - 100, y); bool box = (c >> 16 & 255) < 40 && (c >> 8 & 255) > 140 && (c & 255) > 140; if (box && !was) { l.Boxes++; l.BoxAt = y - Top; } was = box; }
    return l; }
  public static double Top = 84;

  // What went wrong between two moments. `way`: 1 when the page may only go down, -1 only up, 0 both.
  public static string Report(int way) { long empty = 0, torn = 0, twice = 0, astray = 0, back = 0; double far = 0, gap = 0;
    for (int i = 1; i < Looks.Count; i++) { var l = Looks[i]; var p = Looks[i - 1]; long ms = l.Ms - p.Ms; gap = Math.Max(gap, ms);
      if (l.Unread > l.Rows / 8) empty += ms; if (l.Off > 2) torn += ms; if (l.Boxes > 1) twice += ms; else if (l.Boxes == 0 || Math.Abs(l.BoxAt - 200) > 6) astray += ms;
      if (way != 0 && l.At >= 0 && p.At >= 0 && (l.At - p.At) * way < -20) { back++; far = Math.Max(far, Math.Abs(l.At - p.At)); } }
    return "unclear " + empty + " ms, torn " + torn + " ms, side box twice " + twice + " ms, elsewhere " + astray + " ms, " + back + " jumps back (up to " + far.ToString("0") + "), " + Looks.Count + " looks, longest gap " + gap; }
  public static double Last { get { return Looks.Count == 0 ? -1 : Looks[Looks.Count - 1].At; } }
}
