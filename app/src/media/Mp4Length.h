#ifndef MP4LENGTH_H
#define MP4LENGTH_H

#include <stdio.h>
#include <string.h>

// Length in ms from moov's mvhd, or mvex's mehd when fragmented (mvhd says 0 and mm-renderer then reports none). 0 when
// unreadable or fragmented without mehd.
namespace Mp4Length
{
inline unsigned long long be(const unsigned char *p, int n)
{
    unsigned long long v = 0;
    for (int i = 0; i < n; ++i) {
        v = v << 8 | p[i];
    }
    return v;
}

// moov may come after mdat, so boxes are skipped by size, not read.
inline void walk(FILE *f, long at, long end, unsigned long long &scale, unsigned long long &whole,
                 unsigned long long &fragments, bool &mvex)
{
    unsigned char h[16];
    while (at + 8 <= end && fseek(f, at, SEEK_SET) == 0 && fread(h, 1, 8, f) == 8) {
        unsigned long long size = be(h, 4);
        long head = 8;
        if (size == 1) {
            if (fread(h + 8, 1, 8, f) != 8) {
                return;
            }
            size = be(h + 8, 8);
            head = 16;
        } else if (size == 0) {
            size = (unsigned long long)(end - at);
        }
        if (size < (unsigned long long)head || size > (unsigned long long)(end - at)) {
            return;
        }
        const long body = (long)size - head;
        unsigned char b[32];
        if (memcmp(h + 4, "moov", 4) == 0 || memcmp(h + 4, "mvex", 4) == 0) {
            mvex = mvex || memcmp(h + 4, "mvex", 4) == 0;
            walk(f, at + head, at + (long)size, scale, whole, fragments, mvex);
        } else if (memcmp(h + 4, "mvhd", 4) == 0 && body >= 32 && fread(b, 1, 32, f) == 32) {
            // Version 0: 4-byte fields; version 1: 8 bytes but the timescale. All ones is "unknown".
            const bool wide = b[0] == 1;
            scale = be(b + (wide ? 20 : 12), 4);
            whole = be(b + (wide ? 24 : 16), wide ? 8 : 4);
            if (whole == (wide ? ~0ULL : 0xFFFFFFFFULL)) {
                whole = 0;
            }
        } else if (memcmp(h + 4, "mehd", 4) == 0 && body >= 8 && fread(b, 1, 8, f) == 8) {
            const bool wide = b[0] == 1;
            if (!wide || (body >= 12 && fread(b + 8, 1, 4, f) == 4)) {
                fragments = be(b + 4, wide ? 8 : 4);
            }
        }
        at += (long)size;
    }
}

struct Info
{
    long long ms;
    bool fragmented;
};

// fragmented: moov has an mvex box. The phone's player plays such a file but can't seek in it.
inline Info info(const char *path)
{
    Info r = {0, false};
    FILE *f = fopen(path, "rb");
    if (!f) {
        return r;
    }
    unsigned long long scale = 0, whole = 0, fragments = 0;
    bool mvex = false;
    if (fseek(f, 0, SEEK_END) == 0) {
        walk(f, 0, ftell(f), scale, whole, fragments, mvex);
    }
    fclose(f);
    const unsigned long long length = whole > 0 ? whole : fragments;
    r.ms = scale > 0 ? (long long)(length * 1000 / scale) : 0;
    r.fragmented = mvex && whole == 0;
    return r;
}

inline long long ms(const char *path)
{
    return info(path).ms;
}

inline bool fragmented(const char *path)
{
    return info(path).fragmented;
}
}

#endif
