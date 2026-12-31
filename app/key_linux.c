// The key that the cookie file is locked with. It lives in the desktop's keyring, which opens when the user signs in. A
// Linux without one keeps the key in a file that is the user's alone, in another folder than the cookies.
#include <dlfcn.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

enum { KEY = 32, HEX = KEY * 2 };

// From libsecret's header, so that it isn't needed for building.
typedef struct { const char *name; int type; } Attribute;
typedef struct { const char *name; int flags; Attribute attributes[32]; int reserved; void *more[7]; } Schema;
typedef char *(*Lookup)(const Schema *, void *, void **, ...);
typedef int (*Store)(const Schema *, const char *, const char *, const char *, void *, void **, ...);
static const Schema schema = { "hu.artery.Cookies", 0, { { "use", 0 } }, 0, { 0 } };

static int from_hex(const char *hex, uint8_t *key) {
    if (!hex || strlen(hex) != HEX) return 0;
    for (int i = 0; i < KEY; i++) if (sscanf(hex + 2 * i, "%2hhx", &key[i]) != 1) return 0;
    return 1;
}

static int key_path(char *path, size_t room, int make) {
    const char *state = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
    char base[3072];
    if (state && *state == '/') snprintf(base, sizeof base, "%s", state);
    else if (home) {
        snprintf(base, sizeof base, "%s/.local", home); if (make) mkdir(base, 0700);
        snprintf(base, sizeof base, "%s/.local/state", home);
    } else return 0;
    if (make) mkdir(base, 0700);
    snprintf(path, room, "%s/artery", base);
    if (make) mkdir(path, 0700);
    size_t n = strlen(path);
    return snprintf(path + n, room - n, "/key") < (int)(room - n);
}

static int read_key(uint8_t *key) {
    char path[4096];
    int f = key_path(path, sizeof path, 0) ? open(path, O_RDONLY | O_CLOEXEC) : -1;
    if (f < 0) return 0;
    int good = read(f, key, KEY) == KEY;
    close(f);
    return good;
}

static int write_key(const uint8_t *key) {
    char path[4096];
    int f = key_path(path, sizeof path, 1) ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600) : -1;
    if (f < 0) return 0;
    int good = fchmod(f, 0600) == 0 && write(f, key, KEY) == KEY;
    return close(f) == 0 && good;
}

static int store(void *lib, const uint8_t *key) {
    Store keep = (Store)dlsym(lib, "secret_password_store_sync");
    char hex[HEX + 1];
    void *error = NULL;
    for (int i = 0; i < KEY; i++) sprintf(hex + 2 * i, "%02x", key[i]);
    return keep && keep(&schema, NULL, "Artery cookies", hex, NULL, &error, "use", "cookies", NULL) && !error;
}

// The key, a new one the first time. False when none can be kept.
static int find_key(uint8_t *out) {
    void *lib = dlopen("libsecret-1.so.0", RTLD_LAZY), *error = NULL;
    Lookup find = lib ? (Lookup)dlsym(lib, "secret_password_lookup_sync") : NULL;
    if (find && from_hex(find(&schema, NULL, &error, "use", "cookies", NULL), out)) return 1;
    int old = read_key(out);
    if (!old && getrandom(out, KEY, 0) != KEY) return 0;
    char path[4096];
    // A keyring that is there by now takes over the key of the file.
    if (find && !error && store(lib, out)) { if (old && key_path(path, sizeof path, 0)) unlink(path); return 1; }
    return old || write_key(out);
}

// Writes the key and returns its length, or 0. The keyring is asked once only.
int artery_files_key(uint8_t *out, size_t room) {
    static uint8_t key[KEY];
    static int known;
    if (room < KEY || !(known = known || find_key(key))) return 0;
    memcpy(out, key, KEY);
    return KEY;
}
