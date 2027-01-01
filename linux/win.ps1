# Lets the window tests run against the Linux version in Ubuntu (WSL): test\win.ps1 loads this when ARTERY_LINUX is set.
# The tests stay as they are. Only the Windows functions they steer the window with are swapped for ones that ask
# linux\hands.py, and `Start-Process` starts the window and the test sites in Ubuntu.
$Far = @'

// Talks to linux/hands.py: one line of JSON there, one back, and the points of a picture after it.
public static class Far {
  static System.Net.Sockets.TcpClient line; static System.IO.Stream wire; static readonly object one = new object(); public static System.Diagnostics.Process Wsl;
  public static bool Open(int port) { try { line = new System.Net.Sockets.TcpClient("127.0.0.1", port) { NoDelay = true }; wire = line.GetStream(); wire.ReadTimeout = 8000; return true; } catch (Exception) { return false; } }
  public static string Ask(string json) { byte[] none; return Ask(json, out none); }
  static string Ask(string json, out byte[] points) { points = null; lock (one) { try { var b = System.Text.Encoding.UTF8.GetBytes(json + "\n"); wire.Write(b, 0, b.Length);
      var s = new System.IO.MemoryStream(); for (int c; (c = wire.ReadByte()) != 10; ) { if (c < 0) return ""; s.WriteByte((byte)c); } string got = System.Text.Encoding.UTF8.GetString(s.ToArray());
      if (got.StartsWith("#")) { var n = got.Substring(1).Split(' '); points = new byte[int.Parse(n[0]) * int.Parse(n[1]) * 4]; for (int k = 0; k < points.Length; ) { int m = wire.Read(points, k, points.Length - k); if (m <= 0) return ""; k += m; } }
      return got; } catch (Exception) { return ""; } } }
  static void Click(int x, int y) { var l = (IntPtr)(y << 16 | x); Post(0x200, IntPtr.Zero, l); Post(0x201, IntPtr.Zero, l); Post(0x202, IntPtr.Zero, l); System.Threading.Thread.Sleep(300); }
  // The menu of the title bar has nothing of ours on Linux. The settings have the same: the task manager, and the four switches.
  static void Settings(int i) { Click(1177, 61); if (i == 0) { Click(278, 772); return; } Click(227, new[] { 232, 277, 317, 357 }[i - 1]); Click(1177, 61); }
  static string At(IntPtr l) { long v = (long)l; return ",\"x\":" + (short)(v & 0xffff) + ",\"y\":" + (short)(v >> 16 & 0xffff) + "}"; }
  public static bool Post(uint m, IntPtr w, IntPtr l) { long v = (long)w; if (m == 0x112) { Settings((int)(v - 0x1000) / 0x10); return true; } string d = m == 0x200 ? "move" : m == 0x201 ? "down" : m == 0x202 ? "up" : m == 0x204 ? "rightdown" : m == 0x205 ? "rightup" : "";
    if (d != "") Ask("{\"do\":\"" + d + "\"" + At(l)); else if (m == 0x20A) Ask("{\"do\":\"wheel\",\"by\":" + (short)(v >> 16 & 0xffff) + At(l));
    else if (m == 0x102) Ask("{\"do\":\"char\",\"key\":" + v + "}"); else if (m == 0x100) Ask("{\"do\":\"key\",\"key\":" + v + "}"); else if (m == 0x10) Ask("{\"do\":\"close\"}"); return true; }
  public static bool Draw(IntPtr dc) { byte[] p; string got = Ask("{\"do\":\"picture\"}", out p); if (p == null || p.Length == 0) return false; var n = got.Substring(1).Split(' '); int w = int.Parse(n[0]), h = int.Parse(n[1]);
    using (var b = new Bitmap(w, h, PixelFormat.Format32bppRgb)) { var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppRgb); Marshal.Copy(p, 0, d.Scan0, p.Length); b.UnlockBits(d);
      using (var g = Graphics.FromHdc(dc)) g.DrawImageUnscaled(b, 0, 0); } return true; }
  public static W.R Size() { var r = new W.R(); var n = Ask("{\"do\":\"size\"}").Split(' '); if (n.Length == 2) { r.Ri = int.Parse(n[0]); r.B = int.Parse(n[1]); } return r; }
}
public static class Keys2 { public static string Ctrl(IntPtr h, int vk, bool shift = false) { Far.Ask("{\"do\":\"key\",\"ctrl\":1,\"shift\":" + (shift ? 1 : 0) + ",\"key\":" + vk + "}"); System.Threading.Thread.Sleep(150); return ""; } }
// What the tests know about the program: as System.Diagnostics.Process says it.
public class FarApp { public System.Diagnostics.Process P; public int Id { get { return P.Id; } } public bool HasExited { get { return P.HasExited; } } public int ExitCode { get { return P.ExitCode; } }
  public string MainWindowTitle = ""; public IntPtr MainWindowHandle { get { return MainWindowTitle == "" ? IntPtr.Zero : (IntPtr)1; } }
  public void Refresh() { MainWindowTitle = P.HasExited ? "" : Far.Ask("{\"do\":\"title\"}"); } public bool WaitForExit(int ms) { return P.WaitForExit(ms); } public void WaitForExit() { P.WaitForExit(); }
  public bool CloseMainWindow() { Far.Ask("{\"do\":\"close\"}"); return true; } }
'@
$LinuxCalls = @{
  SetThreadDpiAwarenessContext = '{ return c; }'; GetDpiForWindow = '{ return 96; }'; PostMessageW = '{ return Far.Post(m, w, l); }'
  PrintWindow = '{ return Far.Draw(dc); }'; ClientToScreen = '{ return true; }'; GetClientRect = '{ r = Far.Size(); return true; }'
  EnableWindow = '{ return true; }'; Hidden = '{ return false; }' }

# Gives each imported function of the `W` class its Linux body.
function Use-Linux($code) {
  foreach ($name in $LinuxCalls.Keys) { $code = [regex]::Replace($code, "\[DllImport[^\]]*\] public static extern ([^;]*\b$name\([^;]*\));", { param($m) "public static $($m.Groups[1].Value) $($LinuxCalls[$name])" }) }
  $code
}

# The same questions as in test\win.ps1, answered in Ubuntu.
function Get-Family { [Far]::Ask('{"do":"family"}') -split ';' | Where-Object { $_ } | ForEach-Object { $p = $_ -split ' '; [pscustomobject]@{ Id = [int]$p[0]; Parent = [int]$p[1]; Name = $p[2]; MB = [int]$p[3] } } }
function Find-Left($ids) { @(wsl.exe -d artery-linux -- ps -o pid= -p ($ids -join ',')) | Where-Object { $_ } }
function Stop-One($id) { wsl.exe -d artery-linux -- kill -9 $id }
# Private windows that a test opened.
function Find-Private { @(wsl.exe -d artery-linux -- pgrep -f '/Artery --private') }
function Stop-Private($ids) { wsl.exe -d artery-linux -- kill @ids }
function ConvertTo-Ubuntu($path) { $p = (Resolve-Path $path.Trim('"')).Path; "/mnt/$($p.Substring(0, 1).ToLower())$($p.Substring(2).Replace('\', '/'))" }
$HandsAt = 20000 + (Get-Random 20000)

# Starts the window or a test site in Ubuntu; everything else as usual.
function Start-Process($FilePath, $ArgumentList, [switch]$PassThru, $WindowStyle, $RedirectStandardError) {
  $start = @('-d', 'artery-linux', '--'); $hands = ConvertTo-Ubuntu "$PSScriptRoot\..\linux\hands.py"
  $env:WSLENV = 'ARTERY_SETTINGS/p:ARTERY_DOWNLOADS/p:ARTERY_CHOOSE/p:ARTERY_NAP:ARTERY_APP/p'
  if ($FilePath -eq 'python') { $start += @('python3', $hands, 'site', (ConvertTo-Ubuntu $ArgumentList[0]), $ArgumentList[1]) }
  elseif ($FilePath -eq $Exe) { $script:HandsAt++; $start += @('python3', $hands, "$HandsAt") + @($ArgumentList | Where-Object { $_ }) }
  else { return Microsoft.PowerShell.Management\Start-Process @PSBoundParameters }
  $more = if ($RedirectStandardError) { @{ RedirectStandardError = $RedirectStandardError } } else { @{ RedirectStandardError = "$env:TEMP\artery-hands-$PID.txt" } }
  $p = Microsoft.PowerShell.Management\Start-Process wsl.exe -ArgumentList $start -PassThru -NoNewWindow -RedirectStandardOutput "$env:TEMP\artery-hands-$PID-$(Get-Random).out" @more
  $null = $p.Handle
  if ($FilePath -eq 'python') { return $p }
  for ($i = 0; $i -lt 50 -and !$p.HasExited -and ![Far]::Open($HandsAt); $i++) { Start-Sleep -Milliseconds 100 }
  $app = New-Object FarApp; $app.P = $p; $app
}
