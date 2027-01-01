// Finds FFmpeg's libraries. The versions are those of the headers this was compiled with.
#include "media_ff.h"
#include "media_sys.h"

FFmpeg ff;
int ff_ready;

typedef struct { const char *name; void (**to)(void); } Symbol;
#define FF_SYMBOL(name) { #name, (void (**)(void))&ff.name },

static void *load(const char *library, int version, const Symbol *symbols, int n) {
    void *l = sys_library(library, version);
    if (!l) return NULL;
    for (int i = 0; i < n; i++) if (!(*symbols[i].to = (void (*)(void))sys_symbol(l, symbols[i].name))) return NULL;
    return l;
}

#define LOAD(library, version, list) load(library, version, (const Symbol[]){ list(FF_SYMBOL) }, sizeof((const Symbol[]){ list(FF_SYMBOL) }) / sizeof(Symbol))

// In the order in which they need each other.
void *ff_load(void) {
    void *formats = NULL;
    ff_ready = LOAD("avutil", LIBAVUTIL_VERSION_MAJOR, FF_UTIL) && LOAD("swresample", LIBSWRESAMPLE_VERSION_MAJOR, FF_RESAMPLE)
        && LOAD("avcodec", LIBAVCODEC_VERSION_MAJOR, FF_CODEC) && (formats = LOAD("avformat", LIBAVFORMAT_VERSION_MAJOR, FF_FORMAT))
        && LOAD("swscale", LIBSWSCALE_VERSION_MAJOR, FF_SCALE);
    if (ff_ready) ff.av_log_set_level(AV_LOG_QUIET);
    return formats;
}
