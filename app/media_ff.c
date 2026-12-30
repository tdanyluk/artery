// Finds FFmpeg's libraries. The versions are those of the headers this was compiled with.
#include "media_ff.h"
#include "media_sys.h"

FFmpeg ff;

typedef struct { const char *name; void (**to)(void); } Symbol;
#define FF_SYMBOL(name) { #name, (void (**)(void))&ff.name },

static int load(const char *library, int version, const Symbol *symbols, int n) {
    void *l = sys_library(library, version);
    if (!l) return 0;
    for (int i = 0; i < n; i++) if (!(*symbols[i].to = (void (*)(void))sys_symbol(l, symbols[i].name))) return 0;
    return 1;
}

#define LOAD(library, version, list) load(library, version, (const Symbol[]){ list(FF_SYMBOL) }, sizeof((const Symbol[]){ list(FF_SYMBOL) }) / sizeof(Symbol))

// In the order in which they need each other.
static int load_all(void) {
    int good = LOAD("avutil", LIBAVUTIL_VERSION_MAJOR, FF_UTIL) && LOAD("swresample", LIBSWRESAMPLE_VERSION_MAJOR, FF_RESAMPLE)
        && LOAD("avcodec", LIBAVCODEC_VERSION_MAJOR, FF_CODEC) && LOAD("avformat", LIBAVFORMAT_VERSION_MAJOR, FF_FORMAT)
        && LOAD("swscale", LIBSWSCALE_VERSION_MAJOR, FF_SCALE);
    if (good) ff.av_log_set_level(AV_LOG_QUIET);
    return good;
}

int ff_load(void) {
    static SysLock lock;
    static int tried, good;
    sys_lock(&lock);
    if (!tried) good = load_all();
    tried = 1;
    sys_unlock(&lock);
    return good;
}
