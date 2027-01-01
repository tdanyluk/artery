// Files outside of the page. The Linux half of files_win.c; texts are UTF-8.
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// What the command writes, without the end of the last line. Returns the length, 0 when it fails or writes nothing.
static int answer(const char *command, uint8_t *out, size_t room) {
    FILE *p = popen(command, "r");
    if (!p) return 0;
    size_t n = fread(out, 1, room, p);
    if (pclose(p) != 0 || n == room) return 0;
    while (n > 0 && out[n - 1] == '\n') n--;
    return (int)n;
}

// A path as C wants it. Returns 0 when it is too long.
static int plain(const uint8_t *path, size_t n, char *out, size_t room) {
    if (n == 0 || n >= room) return 0;
    memcpy(out, path, n);
    out[n] = 0;
    return 1;
}

// The user's Downloads folder, whatever it is called in their language. Returns its length, 0 when there is none.
int artery_files_downloads(uint8_t *out, size_t room) {
    const char *home = getenv("HOME");
    int n = answer("xdg-user-dir DOWNLOAD 2>/dev/null", out, room);
    // The answer is the home folder itself when no other was ever set.
    if (!home || (n > 0 && ((size_t)n != strlen(home) || memcmp(out, home, (size_t)n)))) return n;
    n = snprintf((char *)out, room, "%s/Downloads", home);
    return n > 0 && (size_t)n < room ? n : 0;
}

// Opens the folder of a file. Never opens the file itself. The program in between ends at once, so none is left over.
void artery_files_reveal(const uint8_t *path, size_t n) {
    char folder[4096];
    while (n > 0 && path[n - 1] != '/') n--;
    if (!plain(path, n, folder, sizeof folder)) return;
    pid_t between = fork();
    if (between == 0) {
        if (fork() == 0) execlp("xdg-open", "xdg-open", folder, (char *)NULL);
        _exit(0);
    }
    if (between > 0) waitpid(between, NULL, 0);
}

// Linux has no such mark: a new file can't be run there until the user allows it.
int artery_files_mark(const uint8_t *path, size_t n) { (void)path; (void)n; return 1; }

// GNOME's dialog or KDE's. Writes the chosen paths, one per line. Returns their length, 0 when it was cancelled.
int artery_files_choose(int many, uint8_t *out, size_t room) {
    return answer(many ? "if command -v zenity >/dev/null; then zenity --file-selection --multiple --separator='\n' 2>/dev/null; "
                         "else kdialog --getopenfilename . --multiple --separate-output 2>/dev/null; fi"
                       : "if command -v zenity >/dev/null; then zenity --file-selection 2>/dev/null; "
                         "else kdialog --getopenfilename . 2>/dev/null; fi", out, room);
}

// The menu of the desktop, for the AppImage: linux/menu.sh is beside the program there and nowhere else.
// what: 0 only asks, 1 puts Artery in, 2 takes it out. Returns 1 when it is there, 0 when not, -1 without the AppImage.
int artery_files_menu(int what) {
    static const char *const words[] = { "there", "add", "remove" };
    char script[4096];
    ssize_t n = readlink("/proc/self/exe", script, sizeof script - 9);
    if (n <= 0 || !getenv("APPIMAGE")) return -1;
    script[n] = 0;
    strcpy(strrchr(script, '/') + 1, "menu.sh");
    if (access(script, X_OK) != 0) return -1;
    for (int i = what; ; i = 0) {
        int end = -1;
        pid_t child = fork();
        if (child == 0) { execl(script, script, words[i], (char *)NULL); _exit(127); }
        if (child > 0) waitpid(child, &end, 0);
        if (i == 0) return end == 0;
    }
}

// Linux itself doesn't encrypt for one user: key_linux.c and jar_lock.blood do.
int artery_files_seal(const uint8_t *text, size_t n, uint8_t *out, size_t room) { (void)text; (void)n; (void)out; (void)room; return 0; }
int artery_files_open(const uint8_t *text, size_t n, uint8_t *out, size_t room) { (void)text; (void)n; (void)out; (void)room; return 0; }

// Makes the file if there is none, and lets only the user read it. Returns 0 when that can't be done.
int artery_files_own(const uint8_t *path, size_t n) {
    char name[4096];
    if (!plain(path, n, name, sizeof name)) return 0;
    int f = open(name, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (f < 0) return 0;
    int good = fchmod(f, 0600) == 0;
    close(f);
    return good;
}

// Writes a file that only the user can read. Returns 0 when that can't be done.
int artery_files_mine(const uint8_t *path, size_t n, const uint8_t *text, size_t size) {
    char name[4096];
    if (!artery_files_own(path, n) || !plain(path, n, name, sizeof name)) return 0;
    int f = open(name, O_WRONLY | O_TRUNC | O_CLOEXEC);
    if (f < 0) return 0;
    int good = write(f, text, size) == (ssize_t)size;
    close(f);
    return good;
}
