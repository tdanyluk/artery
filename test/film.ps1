# Films one Artery window doing a few things, for the README. It asks the window for its picture, so nothing else
# on the screen gets into the film. film.ps1 -Url … -Out film.mp4 -Do "3 wheel 600 500 -120 20; 8 click 100 200; 12 end"
# The steps `usual` and `whole SECONDS` film the title bar and the round corners too, as Windows shows them: for an .mkv that becomes an animation.
param([string]$Url, [string]$Out, [string]$Do, [string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Settings = '', [int]$Fps = 30,
  [string]$FFmpeg = (Get-Item "$PSScriptRoot\..\.work\ffmpeg-N-131207\files\*\bin\ffmpeg.exe").FullName)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\win.ps1"
Remove-Item env:ARTERY_ICON -ErrorAction SilentlyContinue
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Diagnostics; using System.Drawing; using System.Drawing.Imaging; using System.IO; using System.Runtime.InteropServices; using System.Threading;
public class Film {
  [DllImport("user32.dll")] static extern IntPtr GetWindowLongPtrW(IntPtr h, int i);
  [DllImport("user32.dll")] static extern IntPtr SetWindowLongPtrW(IntPtr h, int i, IntPtr v);
  [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int t, uint f);
  // A test window has the small title bar of a tool, to stay out of the taskbar. This gives it the usual one.
  public static void Usual(IntPtr h) { SetWindowLongPtrW(h, -20, (IntPtr)((long)GetWindowLongPtrW(h, -20) & ~0x80L)); SetWindowPos(h, IntPtr.Zero, 0, 0, 0, 0, 0x37); }
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
  volatile bool on = true; Thread run; public int Taken;
  public Film(IntPtr h, int w, int t, int fps, string ffmpeg, string to) { run = new Thread(() => {
    SetThreadDpiAwarenessContext((IntPtr)(-4));
    var i = new ProcessStartInfo(ffmpeg, "-hide_banner -loglevel error -y -f rawvideo -pix_fmt bgra -s " + w + "x" + t + " -r " + fps + " -i - -vf scale=1200:-2:flags=lanczos -c:v h264_mf -b:v 6M -pix_fmt yuv420p -movflags +faststart \"" + to + "\"") { UseShellExecute = false, RedirectStandardInput = true, CreateNoWindow = true };
    using (var p = Process.Start(i)) using (var b = new Bitmap(w, t, PixelFormat.Format32bppRgb)) {
      var bytes = new byte[w * t * 4]; var sw = Stopwatch.StartNew(); long sent = 0; var pipe = p.StandardInput.BaseStream;
      while (on) {
        using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
        var d = b.LockBits(new Rectangle(0, 0, w, t), ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb); Marshal.Copy(d.Scan0, bytes, 0, bytes.Length); b.UnlockBits(d); Taken++;
        // A slow picture is shown for longer, so the film keeps the real time.
        for (long due = sw.ElapsedMilliseconds * fps / 1000; sent <= due; sent++) pipe.Write(bytes, 0, bytes.Length);
        while (on && sw.ElapsedMilliseconds * fps / 1000 < sent) Thread.Sleep(1);
      }
      pipe.Close(); p.WaitForExit(); } }); run.Start(); }
  public void End() { on = false; run.Join(); }
}
'@
$env:ARTERY_SETTINGS = "$env:TEMP\artery-film.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
if ($Settings) { Copy-Item $Settings $env:ARTERY_SETTINGS }

function Do-Step($s) {
  switch ($s[1]) {
    'film' { $r = New-Object W+R; [void][W]::GetClientRect($h, [ref]$r); $script:film = New-Object Film $h, ($r.Ri - $r.Ri % 2), ($r.B - $r.B % 2), $Fps, $FFmpeg, $Out }
    'usual' { [Film]::Usual($h) }
    'whole' { $from = "gfxcapture=hwnd=$($h):capture_cursor=0:capture_border=1:max_framerate=$Fps,hwdownload,format=bgra"
      $script:whole = Start-Process $FFmpeg -ArgumentList '-hide_banner -loglevel error -y -f lavfi -i', $from, '-t', $s[2], '-c:v ffv1 -pix_fmt bgra', "`"$Out`"" -PassThru -WindowStyle Hidden }
    'click' { [W]::Click($h, [int]$s[2], [int]$s[3]) }
    'wheel' { for ($i = 0; $i -lt [int]$s[5]; $i++) { [W]::Wheel($h, [int]$s[2], [int]$s[3], [int]$s[4]); Start-Sleep -Milliseconds 50 } }
    'type' { [W]::Type($h, $s[2]); [W]::Key($h, 13) }
    'shot' { [W]::Shot($h, [IO.Path]::GetFullPath($s[2])) }
  }
}
try {
  Start-App $Url; $sw = [Diagnostics.Stopwatch]::StartNew(); $film = $whole = $null
  foreach ($step in $Do -split ';') {
    $s = @($step.Trim() -split ' ')
    while ($sw.Elapsed.TotalSeconds -lt [double]$s[0]) { Start-Sleep -Milliseconds 20 }
    Do-Step $s
  }
  if ($film) { $film.End(); "filmed $($film.Taken) pictures" }
  if ($whole) { $null = $whole.WaitForExit(20000) }
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
}
