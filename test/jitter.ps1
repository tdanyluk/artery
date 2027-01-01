# Turns the wheel a little up and down, very fast, at many places of a dark page, and looks for white at the top and bottom edge.
param([string]$Exe = "$PSScriptRoot\..\dist\Artery.exe", [string]$Shots = "$PSScriptRoot\shots", [int]$Port = 8837)
$ErrorActionPreference = 'Stop'
$MoreCode = @'

public static class Edge { static bool on; static Thread eye; public static volatile bool Counts; public static int Looks, White; static string save;
  // Looks at the whole page area on a thread of its own, and counts the looks with a white line in them.
  public static void Begin(IntPtr h, string path) { on = true; Looks = White = 0; save = path; eye = new Thread(() => { W.SetThreadDpiAwarenessContext((IntPtr)(-4)); while (on) Look(h); }); eye.Start(); }
  public static void End() { on = false; eye.Join(); }
  static void Look(IntPtr h) { W.R r; W.GetClientRect(h, out r); double s = r.Ri / 1200.0; using (var b = new Bitmap(r.Ri, r.B)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); W.PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
    if (!Counts) return; Looks++; for (int y = (int)(84*s); y < r.B - 34*s; y += 4) { var c = b.GetPixel(r.Ri * 2 / 3, y); if (c.R > 200 && c.G > 200 && c.B > 200) { White++; if (save != "") { b.Save(save); save = ""; } return; } } } }
}
'@
. "$PSScriptRoot\win.ps1"
$script:fails = 0; $env:ARTERY_SETTINGS = "$env:TEMP\artery-jitter-$Port.json"; Remove-Item $env:ARTERY_SETTINGS -ErrorAction SilentlyContinue
$site = Start-Process python -ArgumentList "`"$PSScriptRoot\jitter.py`"", $Port -PassThru -WindowStyle Hidden
try {
  Start-Sleep -Milliseconds 700; Start-App "http://127.0.0.1:$Port/"; Wait-Title 'the page is dark' 'dark*' 12; Start-Sleep 1
  [Edge]::Begin($h, "$Shots\jitter.png")
  for ($place = 0; $place -lt 12; $place++) {
    # To a new place, and a rest there. Then up and down around it: three turns each way, so that they don't cancel each other.
    for ($i = 0; $i -lt 12; $i++) { [W]::Wheel($h, 500, 400, -140); Start-Sleep -Milliseconds 15 }; Start-Sleep -Milliseconds 1100; [Edge]::Counts = $true
    for ($i = 0; $i -lt 42; $i++) { [W]::Wheel($h, 500, 400, $(if ([Math]::Floor(($i + 2) / 4) % 2) { -40 } else { 40 })); Start-Sleep -Milliseconds 15 }; [Edge]::Counts = $false
  }
  [Edge]::End(); $ok = [Edge]::White -eq 0; if (!$ok) { $script:fails++ }
  $app.Refresh(); "INFO $($app.MainWindowTitle)"
  "$(if ($ok) { 'PASS' } else { 'FAIL' }) no white at the edges ($([Edge]::White) of $([Edge]::Looks) looks had some)"
} finally {
  if ($app -and !$app.HasExited) { Stop-Process -Id $app.Id -Force }
  Stop-Process -Id $site.Id -Force -ErrorAction SilentlyContinue; Remove-Item "$env:ARTERY_SETTINGS*" -Recurse -ErrorAction SilentlyContinue
}
"$script:fails failed"; exit $script:fails
