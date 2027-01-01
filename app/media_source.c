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

// Whether a cookie, a line of `media.blood`, may go to `url`. FFmpeg itself doesn't know `secure`, and it takes
// "other-example.com" for a part of "example.com".
static int cookie_fits(const char *line, size_t n, const char *url) {
    char text[4096], *domain;
    const char *host = strstr(url, "://");
    if (!host) return 0;
    host += 3;
    size_t end = strcspn(host, "/?#");
    for (size_t i = 0; i < end; i++) if (host[i] == '@') { host += i + 1; end -= i + 1; i = (size_t)-1; }
    size_t h = strcspn(host, ":/?#"), d;
    if (n >= sizeof text) return 0;
    memcpy(text, line, n); text[n] = 0;
    if (!(domain = strstr(text, "; domain="))) return 0;
    if (strstr(text, "; secure") && !starts(url, "https://")) return 0;
    domain += 9;
    int below = *domain == '.';     // Without the dot it's for that host only
    d = strlen(domain += below);
    if (h < d || !starts(host + h - d, domain)) return 0;
    return h == d || (below && host[h - d - 1] == '.');
}

static void set_cookies(AVDictionary **o, const char *all, const char *url) {
    size_t room = strlen(all) + 2, used = 0;
    char *fit = malloc(room);
    for (size_t n; fit && *all; all += n + (all[n] != 0)) {
        n = strcspn(all, "\n");
        if (!cookie_fits(all, n, url)) continue;
        memcpy(fit + used, all, n);
        fit[used + n] = '\n';
        used += n + 1;
    }
    if (used) { fit[used - 1] = 0; ff.av_dict_set(o, "cookies", fit, 0); }
    free(fit);
}

int source_open(Source **out, const char *url, AVDictionary **options, const Asker *who) {
    AVIOInterruptCB stop = { should_stop, (void *)who->quit };
    AVDictionary *none = NULL, **o = options ? options : &none;
    Web *w = calloc(1, sizeof *w);
    if (!w) return AVERROR(ENOMEM);
    ff.av_dict_set(o, "user_agent", *who->agent ? who->agent : "Mozilla/5.0 Artery", 0);
    if (*who->referer) ff.av_dict_set(o, "referer", who->referer, 0);
    set_cookies(o, who->cookies, url);
    ff.av_dict_set(o, "rw_timeout", "20000000", 0);
    ff.av_dict_set(o, "reconnect", "1", 0);
#ifndef MEDIA_LOCAL_FILES
    // Also after a redirect. One from a safe address to an unsafe one would show the cookies to everybody on the way.
    int safe = starts(url, "https://") && *who->cookies;
    ff.av_dict_set(o, "protocol_whitelist", safe ? "https,tls,tcp,httpproxy" : "http,https,tls,tcp,httpproxy", 0);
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
