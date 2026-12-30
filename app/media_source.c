// Bytes from the web, for now fetched by FFmpeg itself.
#include <stdlib.h>
#include <string.h>
#include "media_source.h"

#define BUFFER 65536

typedef struct { Source face; AVIOContext *io; } Web;

static int starts(const char *s, const char *with) {
    for (; *with; s++, with++) if ((*s | 32) != *with && *s != *with) return 0;
    return 1;
}

// A page, or a playlist from the web, must not make the browser open local files or other protocols.
int source_allowed(const char *url) {
#ifdef MEDIA_LOCAL_FILES
    if (!strstr(url, "://")) return 1;
#endif
    return starts(url, "http://") || starts(url, "https://");
}

static int web_read(Source *s, uint8_t *to, int n) {
    int got = ff.avio_read_partial(((Web *)s)->io, to, n);
    return got == 0 ? AVERROR_EOF : got;
}

static int64_t web_seek(Source *s, int64_t to, int whence) {
    AVIOContext *io = ((Web *)s)->io;
    return whence & AVSEEK_SIZE ? ff.avio_size(io) : ff.avio_seek(io, to, whence);
}

static void web_close(Source *s) {
    ff.avio_closep(&((Web *)s)->io);
    free(s);
}

static int should_stop(void *quit) { return *(const volatile int *)quit; }

int source_open(Source **out, const char *url, AVDictionary **options, const Asker *who) {
    AVIOInterruptCB stop = { should_stop, (void *)who->quit };
    AVDictionary *none = NULL, **o = options ? options : &none;
    Web *w = calloc(1, sizeof *w);
    if (!w) return AVERROR(ENOMEM);
    ff.av_dict_set(o, "user_agent", *who->agent ? who->agent : "Mozilla/5.0 Artery", 0);
    if (*who->referer) ff.av_dict_set(o, "referer", who->referer, 0);
    if (*who->cookies) ff.av_dict_set(o, "cookies", who->cookies, 0);
    ff.av_dict_set(o, "rw_timeout", "20000000", 0);
    ff.av_dict_set(o, "reconnect", "1", 0);
#ifndef MEDIA_LOCAL_FILES
    // Also after a redirect.
    ff.av_dict_set(o, "protocol_whitelist", "http,https,tls,tcp,httpproxy", 0);
#endif
    int e = ff.avio_open2(&w->io, url, AVIO_FLAG_READ, &stop, o);
    ff.av_dict_free(&none);
    if (e < 0) { free(w); return e; }
    w->face = (Source){ web_read, w->io->seekable ? web_seek : NULL, web_close };
    *out = &w->face;
    return 0;
}

static int io_read(void *s, uint8_t *to, int n) { return ((Source *)s)->read(s, to, n); }
static int64_t io_seek(void *s, int64_t to, int whence) { return ((Source *)s)->seek(s, to, whence); }

int source_io_open(AVIOContext **out, const char *url, AVDictionary **options, const Asker *who) {
    Source *s = NULL;
    if (!source_allowed(url)) return AVERROR(EACCES);
    int e = source_open(&s, url, options, who);
    if (e < 0) return e;
    unsigned char *buffer = ff.av_malloc(BUFFER);
    *out = buffer ? ff.avio_alloc_context(buffer, BUFFER, 0, s, io_read, NULL, s->seek ? io_seek : NULL) : NULL;
    if (*out) return 0;
    ff.av_free(buffer);
    s->close(s);
    return AVERROR(ENOMEM);
}

void source_io_close(AVIOContext **io) {
    if (!*io) return;
    Source *s = (*io)->opaque;
    s->close(s);
    ff.av_freep(&(*io)->buffer);
    ff.avio_context_free(io);
}
