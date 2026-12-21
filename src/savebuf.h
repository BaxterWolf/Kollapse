/* savebuf.h - growing output buffer and sample pitch helpers shared by the writers */
#ifndef SAVEBUF_H
#define SAVEBUF_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_LN2
#define M_LN2 0.69314718055994530942
#endif

typedef struct { unsigned char *b; size_t n, cap; int bad; } out_t;

static inline void put(out_t *o, const void *p, size_t n)
{
    if (o->bad) return;
    if (o->n + n > o->cap) {
        size_t cap = (o->n + n) * 2 + 4096;
        unsigned char *b = realloc(o->b, cap);
        if (!b) { o->bad = 1; return; }
        o->b = b; o->cap = cap;
    }
    memcpy(o->b + o->n, p, n); o->n += n;
}
static inline void p8(out_t *o, int v)  { unsigned char c = (unsigned char)v; put(o, &c, 1); }
static inline void p16(out_t *o, int v) { p8(o, v); p8(o, v >> 8); }
static inline void p32(out_t *o, long v) { p16(o, (int)(v & 0xffff)); p16(o, (int)(v >> 16)); }
static inline void pstr(out_t *o, const char *s, int n) { int i = 0; for (; i < n && s && s[i]; i++) p8(o, s[i]); for (; i < n; i++) p8(o, 0); }
static inline void pname(out_t *o, const char *s, int n)   /* song title at offset 0: never another format's magic */
{
    size_t at = o->n;
    pstr(o, s, n);
    if (!o->bad && (!memcmp(o->b + at, "IMPM", 4) || (n >= 17 && !memcmp(o->b + at, "Extended Module: ", 17)))) o->b[at] |= 0x20;
}
static inline void align16(out_t *o) { while (o->n & 15) p8(o, 0); }
static inline void set16(out_t *o, size_t at, int v) { if (!o->bad) { o->b[at] = (unsigned char)v; o->b[at + 1] = (unsigned char)(v >> 8); } }
static inline void set32(out_t *o, size_t at, long v) { set16(o, at, (int)(v & 0xffff)); set16(o, at + 2, (int)(v >> 16)); }

static inline int out_write(out_t *o, const char *path)          /* write and free; 0 ok */
{
    int r = -1;
    FILE *f = o->bad ? NULL : fopen(path, "wb");
    if (f) { r = fwrite(o->b, 1, o->n, f) == o->n ? 0 : -1; if (fclose(f)) r = -1; }
    free(o->b); o->b = NULL;
    return r;
}

/* sample pitch: libxmp turns a C-speed in Hz into semitones*128+finetune with this exact formula */
static inline int c2spd_fwd(long c2spd) { return (int)(1536.0 * log((double)c2spd / 8363) / M_LN2); }
static inline long c2spd_of(int c, long max)                      /* the C-speed libxmp reads back as exactly c */
{
    double est = 8363.0 * pow(2.0, c / 1536.0);
    long v = (long)est;
    for (int d = -2; d <= 3; d++) { long s = v + d; if (s > 0 && s <= max && c2spd_fwd(s) == c) return s; }
    return est < 1 ? 1 : est > max ? max : (long)(est + 0.5);
}

static inline void lost_list(char *lost, size_t n, int why, const char *const *names, int count)
{
    if (!lost || !n) return;
    lost[0] = 0;
    for (int b = 0; b < count; b++)
        if (why & (1 << b)) { size_t l = strlen(lost); snprintf(lost + l, n - l, "%s%s", l ? ", " : "", names[b]); }
}

/* a sample's loop inside its data, 0 if none: samples libxmp didn't read keep the file's raw loop values */
static inline int smp_loop(const struct xmp_sample *s, int *ls, int *le)
{
    *ls = s->lps < 0 ? 0 : s->lps; *le = s->lpe > s->len ? s->len : s->lpe;
    if (s->data && s->flg & XMP_SAMPLE_LOOP && *ls < *le) return 1;
    *ls = *le = 0;
    return 0;
}

/* the original, read again: unchanged parts are written back as their own bytes.
   type: the libxmp loader that must read it, so its bytes are laid out the way the writer expects */
typedef struct { xmp_context c; const struct xmp_module *m; const unsigned char *b; size_t n; } ref_t;
static inline void ref_open(ref_t *r, const unsigned char *orig, size_t n, const char *type)
{
    struct xmp_module_info mi;
    struct xmp_test_info ti;
    memset(r, 0, sizeof *r);
    if (!orig || !n || xmp_test_module_from_memory(orig, (long)n, &ti) || strcmp(ti.type, type)) return;
    r->c = xmp_create_context();
    if (xmp_load_module_from_memory(r->c, (void *)orig, (long)n) == 0) { xmp_get_module_info(r->c, &mi); r->m = mi.mod; r->b = orig; r->n = n; }
}
static inline void ref_close(ref_t *r) { if (r->m) xmp_release_module(r->c); if (r->c) xmp_free_context(r->c); memset(r, 0, sizeof *r); }
static inline const struct xmp_event *ref_ev(const struct xmp_module *m, int p, int r, int c)
{
    if (!m || p < 0 || p >= m->pat || c < 0 || c >= m->chn || r < 0 || r >= m->xxp[p]->rows) return NULL;
    return &m->xxt[m->xxp[p]->index[c]]->event[r];
}
static inline int same_ev(const struct xmp_event *a, const struct xmp_event *b) { return a && b && !memcmp(a, b, sizeof *a); }
static inline int same_smp(const struct xmp_module *a, const struct xmp_module *b, int i)
{
    if (!a || !b || i >= a->smp || i >= b->smp) return 0;
    const struct xmp_sample *s = &a->xxs[i], *t = &b->xxs[i];
    if (s->len != t->len || s->lps != t->lps || s->lpe != t->lpe || s->flg != t->flg || strcmp(s->name, t->name)) return 0;
    if (!s->data != !t->data) return 0;
    if (!s->data) return 1;                               /* len of an unread sample is whatever the file said */
    return !memcmp(s->data, t->data, (size_t)s->len * (s->flg & XMP_SAMPLE_16BIT ? 2 : 1) * (s->flg & XMP_SAMPLE_STEREO ? 2 : 1));
}
static inline int same_ins(const struct xmp_module *a, const struct xmp_module *b, int i)
{
    if (!a || !b || i >= a->ins || i >= b->ins) return 0;
    const struct xmp_instrument *x = &a->xxi[i], *y = &b->xxi[i];
    if (strcmp(x->name, y->name) || x->vol != y->vol || x->nsm != y->nsm || x->rls != y->rls ||
        memcmp(&x->aei, &y->aei, sizeof x->aei) || memcmp(&x->pei, &y->pei, sizeof x->pei) || memcmp(&x->fei, &y->fei, sizeof x->fei) ||
        memcmp(x->map, y->map, sizeof x->map)) return 0;
    for (int k = 0; k < x->nsm; k++) if (memcmp(&x->sub[k], &y->sub[k], sizeof x->sub[k]) || !same_smp(a, b, x->sub[k].sid)) return 0;
    return 1;
}
static inline int same_chn(const struct xmp_module *a, const struct xmp_module *b)   /* channel count, pans, volumes */
{
    if (!a || !b || a->chn != b->chn) return 0;
    for (int c = 0; c < a->chn; c++) if (a->xxc[c].pan != b->xxc[c].pan || a->xxc[c].vol != b->xxc[c].vol || a->xxc[c].flg != b->xxc[c].flg) return 0;
    return 1;
}
static inline int same_ord(const struct xmp_module *a, const struct xmp_module *b)
{
    return a && b && a->len == b->len && a->rst == b->rst && !memcmp(a->xxo, b->xxo, a->len);
}
static inline int vol64(int v) { return v < 0 ? 0 : v > 64 ? 64 : v; }   /* loaders can leave a volume negative */
static inline int fits(size_t at, size_t len, size_t n) { return at <= n && len <= n - at; }   /* no wrap with a 32-bit size_t */
static inline unsigned rd16(const unsigned char *p) { return p[0] | p[1] << 8; }
static inline unsigned long rd32(const unsigned char *p) { return p[0] | p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24; }
#endif
