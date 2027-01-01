// What the media process may do, asked of Windows: its token's limits, and what opens when a thread of the test borrows
// that token. For media_process.ps1.
public static class Box {
  [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, int id);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll")] static extern bool GetProcessMitigationPolicy(IntPtr p, int which, out uint flags, int size);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateFileW(string path, uint access, uint share, IntPtr safety, uint how, uint flags, IntPtr like);
  [DllImport("advapi32.dll")] static extern bool OpenProcessToken(IntPtr p, uint access, out IntPtr token);
  [DllImport("advapi32.dll")] static extern bool DuplicateTokenEx(IntPtr t, uint access, IntPtr safety, int level, int kind, out IntPtr copy);
  [DllImport("advapi32.dll")] static extern bool ImpersonateLoggedOnUser(IntPtr t);
  [DllImport("advapi32.dll")] static extern bool RevertToSelf();
  [DllImport("advapi32.dll")] static extern bool GetTokenInformation(IntPtr t, int what, IntPtr to, int room, out int n);
  [DllImport("ntdll.dll")] static extern int NtQueryInformationToken(IntPtr t, int what, byte[] to, int room, out int n);
  [DllImport("advapi32.dll")] static extern IntPtr GetSidSubAuthority(IntPtr sid, int i);
  static IntPtr Token(int id) { IntPtr p = OpenProcess(0x400, false, id), t; OpenProcessToken(p, 0xA, out t); CloseHandle(p); return t; }
  static byte[] Ask(IntPtr t, int what, out int first, out int level) { int n; IntPtr to = Marshal.AllocHGlobal(4096); first = level = -1; byte[] all = new byte[0];
    if (GetTokenInformation(t, what, to, 4096, out n)) { all = new byte[n]; Marshal.Copy(to, all, 0, n); first = Marshal.ReadInt32(to); if (what == 25) level = Marshal.ReadInt32(GetSidSubAuthority(Marshal.ReadIntPtr(to), 0)); }
    Marshal.FreeHGlobal(to); return all; }
  static int First(IntPtr t, int what) { int first, level; Ask(t, what, out first, out level); return first; }
  // The strict kind has a mark of this name.
  static int Strict(IntPtr t) { byte[] all = new byte[4096]; int n; return NtQueryInformationToken(t, 39, all, all.Length, out n) >= 0 && System.Text.Encoding.Unicode.GetString(all).Contains("WIN://NOALLAPPPKG") ? 1 : 0; }
  // In a container, of the strict kind, how many uses it may make of Windows, its level (4096 is low), and no new programs.
  public static string Limits(int id) { IntPtr t = Token(id), p = OpenProcess(0x400, false, id); int first, level; uint children, code; Ask(t, 25, out first, out level);
    GetProcessMitigationPolicy(p, 13, out children, 4); GetProcessMitigationPolicy(p, 2, out code, 4);
    string s = "container " + First(t, 29) + ", strict " + Strict(t) + ", uses " + First(t, 30) + ", level " + level + ", no children " + (children & 1) + ", no new code " + (code & 1); CloseHandle(t); CloseHandle(p); return s; }
  static int Open(string path, uint access) { IntPtr h = CreateFileW(path, access, 7, IntPtr.Zero, 3, 0x02000000, IntPtr.Zero); int e = Marshal.GetLastWin32Error(); if (h == (IntPtr)(-1)) return e == 0 ? -1 : e; CloseHandle(h); return 0; }
  [DllImport("kernel32.dll", EntryPoint = "GetLastError")] static extern int LastError();
  // Opens a file or folder to read or write with the rights of process `id`. 0 when it opens, 5 when that is refused.
  public static int Try(int id, string path, bool write) { IntPtr t = Token(id), copy; uint access = write ? 0x40000000u : 0x80000000u; int e; Open(path, 0x80000000u); LastError();
    if (!DuplicateTokenEx(t, 0xC, IntPtr.Zero, 2, 2, out copy)) return -2; if (!ImpersonateLoggedOnUser(copy)) return -3;
    IntPtr h = CreateFileW(path, access, 7, IntPtr.Zero, 3, 0x02000000, IntPtr.Zero); e = LastError(); RevertToSelf(); if (h != (IntPtr)(-1)) { CloseHandle(h); e = 0; }
    CloseHandle(copy); CloseHandle(t); return e; }
}
