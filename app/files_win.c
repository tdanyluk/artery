// Files outside of the page: where downloads go, showing one in its folder, and choosing some to upload. Texts are UTF-8.
#include <windows.h>
#include <sddl.h>
#include <commdlg.h>
#include <knownfolders.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <stdint.h>

enum { ROOM = 32768 };

static int wide(const uint8_t *s, size_t n, WCHAR *out, int room) {
    int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, out, room - 1);
    out[k] = 0;
    return k;
}

static int narrow(const WCHAR *s, uint8_t *out, size_t room) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, (char *)out, (int)room, NULL, NULL);
    return n > 0 ? n - 1 : 0;
}

// The user's Downloads folder. Returns its length, 0 when there is none.
int artery_files_downloads(uint8_t *out, size_t room) {
    PWSTR dir = NULL;
    int n = SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Downloads, 0, NULL, &dir)) ? narrow(dir, out, room) : 0;
    CoTaskMemFree(dir);
    return n;
}

// Opens the folder of a file with the file selected. Never opens the file itself.
void artery_files_reveal(const uint8_t *path, size_t n) {
    static WCHAR w[ROOM];
    wide(path, n, w, ROOM);
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(w);
    if (!item) return;
    SHOpenFolderAndSelectItems(item, 0, NULL, 0);
    ILFree(item);
}

// Tells Windows that a file came from the internet, so that it warns before it runs it.
int artery_files_mark(const uint8_t *path, size_t n) {
    static WCHAR w[ROOM];
    static const char ZONE[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
    DWORD wrote = 0;
    int k = wide(path, n, w, ROOM - 32);
    lstrcpyW(w + k, L":Zone.Identifier");
    HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    WriteFile(f, ZONE, sizeof ZONE - 1, &wrote, NULL);
    CloseHandle(f);
    return wrote == sizeof ZONE - 1;
}

// Windows' own dialog. Writes the chosen paths, one per line. Returns their length, 0 when it was cancelled.
int artery_files_choose(int many, uint8_t *out, size_t room) {
    static WCHAR w[ROOM], path[ROOM];
    size_t used = 0;
    w[0] = 0;
    OPENFILENAMEW o = { .lStructSize = sizeof o, .hwndOwner = GetActiveWindow(), .lpstrFile = w, .nMaxFile = ROOM };
    o.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (many ? OFN_ALLOWMULTISELECT : 0);
    if (!GetOpenFileNameW(&o)) return 0;
    const WCHAR *name = w + lstrlenW(w) + 1;
    if (!many || !*name) return narrow(w, out, room);
    // Several: the folder, then the names.
    for (; *name; name += lstrlenW(name) + 1) {
        if (lstrlenW(w) + lstrlenW(name) + 2 > ROOM || used + 2 > room) break;
        wsprintfW(path, L"%.32000s\\%.500s", w, name);
        used += narrow(path, out + used, room - used - 1);
        out[used++] = '\n';
    }
    return (int)used;
}

// Nothing to do: the text in the file is encrypted.
int artery_files_own(const uint8_t *path, size_t n) { (void)path; (void)n; return 1; }

// Writes a new file that only this user can read, for text that isn't encrypted. Returns 0 when that can't be done.
int artery_files_mine(const uint8_t *path, size_t n, const uint8_t *text, size_t size) {
    WCHAR w[MAX_PATH];
    DWORD wrote = 0;
    int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)n, w, MAX_PATH - 1);
    SECURITY_ATTRIBUTES only = { sizeof only, NULL, FALSE };
    if (k <= 0) return 0;
    w[k] = 0;
    // Nothing from the folder, everything for the owner.
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;OW)", SDDL_REVISION_1, &only.lpSecurityDescriptor, NULL)) return 0;
    DeleteFileW(w);
    HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, &only, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    LocalFree(only.lpSecurityDescriptor);
    if (f == INVALID_HANDLE_VALUE) return 0;
    WriteFile(f, text, (DWORD)size, &wrote, NULL);
    CloseHandle(f);
    return wrote == size;
}

static int copied(BOOL ok, DATA_BLOB *from, uint8_t *out, size_t room) {
    int n = ok && from->cbData <= room ? (int)from->cbData : 0;
    memcpy(out, from->pbData, n);
    if (ok) { SecureZeroMemory(from->pbData, from->cbData); LocalFree(from->pbData); }
    return n;
}

// The installer puts Artery into the start menu.
int artery_files_menu(int what) { (void)what; return -1; }

// Windows keeps its own keys.
int artery_files_key(uint8_t *out, size_t room) { (void)out; (void)room; return 0; }

// Encrypts for this Windows user, and opens it again. Returns the length, 0 when it can't be done.
int artery_files_seal(const uint8_t *plain, size_t n, uint8_t *out, size_t room) {
    DATA_BLOB in = { (DWORD)n, (BYTE *)plain }, made = { 0 };
    return copied(CryptProtectData(&in, L"Artery cookies", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &made), &made, out, room);
}

int artery_files_open(const uint8_t *sealed, size_t n, uint8_t *out, size_t room) {
    DATA_BLOB in = { (DWORD)n, (BYTE *)sealed }, made = { 0 };
    return copied(CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &made), &made, out, room);
}
