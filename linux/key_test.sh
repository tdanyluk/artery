#!/bin/bash
# In Ubuntu: tests where app/key_linux.c keeps the key of the cookie file. A small library of our own stands in for libsecret.
set -e
root=$(cd "$(dirname "$0")/.." && pwd); t=$(mktemp -d); trap 'rm -rf $t' EXIT; cd $t; fails=0
cat > ring.c <<'C'
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fits(va_list a) { return !strcmp(va_arg(a, char *), "use") && !strcmp(va_arg(a, char *), "cookies") && !va_arg(a, char *); }
char *secret_password_lookup_sync(const void *s, void *c, void **e, ...) {
    va_list a; va_start(a, e); if (!fits(a)) abort();
    if (getenv("LOCKED")) { *e = ""; return NULL; }
    static char key[80]; FILE *f = fopen("ring.txt", "r"); return f && fgets(key, sizeof key, f) ? key : NULL;
}
int secret_password_store_sync(const void *s, const char *c, const char *l, const char *key, void *x, void **e, ...) {
    va_list a; va_start(a, e); if (!fits(a)) abort();
    FILE *f = fopen("ring.txt", "w"); return f && fputs(key, f) >= 0 && fclose(f) == 0;
}
C
cat > main.c <<'C'
#include <stdint.h>
#include <stdio.h>
int artery_files_key(uint8_t *out, size_t room);
int main(void) { uint8_t k[32]; if (artery_files_key(k, 32) != 32) return 1; for (int i = 0; i < 32; i++) printf("%02x", k[i]); return 0; }
C
gcc -Wall -o key main.c $root/app/key_linux.c -ldl; mkdir lib; gcc -shared -fPIC -o lib/libsecret-1.so.0 ring.c
export HOME=$t/home DBUS_SESSION_BUS_ADDRESS=unix:path=$t/none; mkdir $HOME; unset XDG_STATE_HOME; file=$HOME/.local/state/artery/key
say() { if [ "$1" = "$2" ]; then echo "PASS $3"; else echo "FAIL $3 ($1, not $2)"; fails=$((fails + 1)); fi; }
one=$(./key); say ${#one} 64 "without a keyring there is a key"; say "$(./key)" "$one" "the same one the next time"
say "$(stat -c %a $file)" 600 "in a file that only the user reads"
say "$(LOCKED=1 LD_LIBRARY_PATH=lib ./key)" "$one" "a keyring that stays locked changes nothing"
say "$(LD_LIBRARY_PATH=lib ./key)" "$one" "a new keyring takes the key over"
say "$(cat ring.txt)" "$one" "it is in the keyring then"; say "$(ls $file 2>/dev/null)" "" "and the file is gone"
say "$(LD_LIBRARY_PATH=lib ./key)" "$one" "and it comes back from there"
# And with GNOME's real keyring, in a session of its own: the first run stores a key, which secret-tool and the second run find.
if command -v gnome-keyring-daemon secret-tool > /dev/null; then
  export HOME=$t/real XDG_RUNTIME_DIR=$t/run; mkdir -m 700 $HOME $XDG_RUNTIME_DIR; file=$HOME/.local/state/artery/key
  cat > real.sh <<'S'
echo -n only-a-test | gnome-keyring-daemon --unlock --components=secrets > /dev/null 2>&1
timeout 20 ./key; echo; timeout 20 secret-tool lookup use cookies; echo; timeout 20 ./key; echo; pkill -P $$ gnome-keyring || true
S
  mapfile -t got < <(timeout 70 dbus-run-session -- bash real.sh 2> real.err)
  say ${#got[0]} 64 "GNOME's keyring: there is a key"; say "${got[1]}" "${got[0]}" "it is in the keyring"
  say "${got[2]}" "${got[0]}" "the next start gets the same"; say "$(ls $file 2>/dev/null)" "" "and no file holds it"
  [ $fails = 0 ] || head -5 real.err
fi
echo "$fails failed"; exit $fails
