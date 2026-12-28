/* Loads GLIDE2X.OVL for test programs. The DOS/4GW that comes with Open Watcom cannot load DLLs (it refuses
 * 3dfx's own file too), so this does the extender's job: pages, relocations, exports by name. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "loadovl.h"

static unsigned char *d, *obj[8]; static unsigned long le;
#define L(o) (*(unsigned long *)(d + (o)))
#define W(o) (*(unsigned short *)(d + (o)))
static void bad(const char *m) { printf("OVL: %s\n", m); exit(2); }

void ovl_load(const char *name) {
    FILE *f = fopen(name, "rb"); long n; unsigned long i, k, page, nobj, tab, map, ftab, frec, data;
    if (!f) bad("not found");
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); d = malloc(n); fread(d, 1, n, f); fclose(f);
    le = L(0x3c); if (memcmp(d + le, "LE", 2)) bad("not LE");
    page = L(le + 0x28); nobj = L(le + 0x44); tab = le + L(le + 0x40); map = le + L(le + 0x48); ftab = le + L(le + 0x68); frec = le + L(le + 0x6c); data = L(le + 0x80);
    for (i = 0; i < nobj; i++) {
        unsigned long o = tab + 24 * i, size = L(o), first = L(o + 12), count = L(o + 16);
        obj[i] = calloc(1, size + page + 16); if (!obj[i]) bad("no memory");
        for (k = 0; k < count; k++) {
            unsigned char *m = d + map + 4 * (first - 1 + k); unsigned long p = (unsigned long)m[0] << 16 | m[1] << 8 | m[2];
            memcpy(obj[i] + k * page, d + data + (p - 1) * page, p == L(le + 0x14) ? L(le + 0x2c) : page);
        }
    }
    for (i = 0; i < nobj; i++) for (k = 0; k < L(tab + 24 * i + 16); k++) {
        unsigned long pg = L(tab + 24 * i + 12) - 1 + k, p = frec + L(ftab + 4 * pg), e = frec + L(ftab + 4 * pg + 4);
        while (p < e) {
            int src = d[p], fl = d[p + 1], c = 1, j; unsigned long off = 0, list; short one = 0; unsigned char *t;
            p += 2; if (fl & 0x43) bad("unexpected relocation");
            if (src & 0x20) c = d[p++]; else { one = (short)W(p); p += 2; }
            t = obj[d[p++] - 1];
            if ((src & 15) != 2) { if (fl & 0x10) { off = L(p); p += 4; } else { off = W(p); p += 2; } }
            list = p; if (src & 0x20) p += 2 * c;
            for (j = 0; j < c; j++) {
                unsigned char *a = obj[i] + k * page + (src & 0x20 ? (short)W(list + 2 * j) : one);
                if ((src & 15) == 7) *(unsigned long *)a = (unsigned long)(t + off);
                else if ((src & 15) == 8) *(unsigned long *)a = (unsigned long)(t + off - (a + 4));
                else bad("unknown relocation");
            }
        }
    }
}

void *ovl_proc(const char *name) {
    unsigned long r = le + L(le + 0x58), o = 1, want = 0;
    while (d[r]) { if (d[r] == strlen(name) && !strnicmp((char *)d + r + 1, name, d[r])) want = W(r + 1 + d[r]); r += d[r] + 3; }
    for (r = le + L(le + 0x5c); want && d[r]; ) {
        unsigned n = d[r], type = d[r + 1], ob; r += 2;
        if (!type) { o += n; continue; }
        ob = W(r); r += 2;
        if (want < o + n) return obj[ob - 1] + L(r + 5 * (want - o) + 1);
        r += 5 * n; o += n;
    }
    printf("OVL: %s missing\n", name); exit(2); return 0;
}

void *ovl_find(const char *plain) {
    unsigned long r = le + L(le + 0x58), n = strlen(plain); char full[64];
    for (; d[r]; r += d[r] + 3) if (d[r] > n + 2 && d[r] < 60 && !strnicmp((char *)d + r + 2, plain, n) && d[r + 2 + n] == '@') {
        memcpy(full, d + r + 1, d[r]); full[d[r]] = 0; return ovl_proc(full); }
    printf("OVL: %s missing\n", plain); exit(2); return 0;
}
