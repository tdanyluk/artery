# Ctrl is a state in Windows, not a message: join the input of the window's thread, set it there only, and let go again.
$MoreCode = @'

public static class Keys2 {
  [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern bool AttachThreadInput(uint a, uint b, bool on);
  [DllImport("user32.dll")] static extern bool SetKeyboardState(byte[] k);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr p);
  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] static extern bool PeekMessageW(byte[] m, IntPtr h, uint a, uint b, uint how);
  public static string Ctrl(IntPtr h, int vk, bool shift = false) { uint me = GetCurrentThreadId(), it = GetWindowThreadProcessId(h, IntPtr.Zero); PeekMessageW(new byte[64], IntPtr.Zero, 0, 0, 0); bool on = AttachThreadInput(me, it, true);
    var k = new byte[256]; k[0x11] = k[0xA2] = 0x80; if (shift) k[0x10] = k[0xA0] = 0x80; SetKeyboardState(k); PostMessageW(h, 0x100, (IntPtr)0x11, (IntPtr)1); PostMessageW(h, 0x100, (IntPtr)vk, (IntPtr)1); System.Threading.Thread.Sleep(150);
    SetKeyboardState(new byte[256]); PostMessageW(h, 0x101, (IntPtr)vk, (IntPtr)unchecked((int)0xC0000001)); PostMessageW(h, 0x101, (IntPtr)0x11, (IntPtr)unchecked((int)0xC0000001)); AttachThreadInput(me, it, false); return on ? "" : "could not join"; }
}
'@
