/* modsave.c - write a libxmp module as a ProTracker-style MOD, the inverse of libxmp's MOD loader.
   M.K. / M!K! for 4 channels, xCHN / xxCH above. 31 samples, 8-bit, 64-row patterns, notes as Amiga periods. */
#include "xmp.h"
#include "modsave.h"
#include "savebuf.h"

enum { L_FX = 1, L_VOL = 2, L_ROWS = 4, L_NOTES = 8, L_CHN = 16, L_INS = 32, L_ENV = 64, L_MULTI = 128,
       L_BIDI = 256, L_LEN = 512, L_DEPTH = 1024, L_LONG = 2048, L_SUB = 4096, L_UNUSED = 8192, L_RST = 16384, L_RANGE = 32768 };
static const char *lost_name[] = { "effects", "vol column", "long patterns", "notes", "channels", "instruments",
                                   "envelopes", "multi-samples", "ping-pong loops", "pattern ends", "16-bit/stereo",
                                   "long samples", "subsongs", "unused patterns", "restart", "notes past 3 octaves" };

static void b16(out_t *o, int v) { p8(o, v >> 8); p8(o, v); }   /* MOD is big-endian */

static int note_of(int period) { return (int)floor(12.0 * log(13696.0 / period) / M_LN2 + 0.5) + 1; }   /* libxmp's */
static int period_of(int n)                               /* 0 if a 12-bit period can't carry note n */
{
    if (n < 1 || n > 120) return 0;                       /* libxmp has no notes past B-9 */
    static const short pt[36] = { 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,   /* ProTracker C-1..B-3 */
                                  428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
                                  214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113 };
    if (n >= 49 && n <= 84) return pt[n - 49];
    int p = (int)(13696.0 / pow(2.0, (n - 1) / 12.0) + 0.5);
    for (int d = 0; d < 6; d++)
        for (int s = -1; s <= 1; s += 2) { int q = p + d * s; if (q > 0 && q < 4096 && note_of(q) == n) return q; }
    return 0;
}

/* libxmp effect -> MOD effect + param; -1 if MOD has none. xm: XM/MOD-style codes, not S3M/IT ones */
static int mod_fx(int t, int p, int xm, int *q)
{
    int x = p & 15, hi = p >> 4;
    *q = p;
    switch (t) {
    case 0x00: return p ? 0 : -1;                                    /* arpeggio */
    case 0xb4: return 0;
    case 0x01: case 0x02:                                             /* portamento; S3M/IT >= E0 are fine slides */
        if (!xm && p >= 0xf0) { *q = (t == 0x01 ? 0x10 : 0x20) | x; return x ? 0xe : -1; }
        if (!xm && p >= 0xe0) { *q = (t == 0x01 ? 0x10 : 0x20) | (x >> 2); return x >> 2 ? 0xe : -1; }
        return t;
    case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0b: case 0x0d: return t;
    case 0xac: return 4;                                              /* fine vibrato */
    case 0x0a: case 0xa4:                                             /* S3M/IT D: xF / Fx are fine slides */
        if (!xm && x == 15 && hi) { *q = 0xa0 | hi; return 0xe; }
        if (!xm && hi == 15 && x) { *q = 0xb0 | x; return 0xe; }
        return 0xa;
    case 0x0c: return 0xc;                                          /* raw: players clamp C41+ */
    case 0x8e: *q = ((p / 10) << 4) | (p % 10); return 0xd;           /* IT break is hex, MOD decimal */
    case 0x0e: return 0xe;                                            /* libxmp keeps MOD's own E subcommands */
    case 0x0f: return 0xf;
    case 0xa3: *q = p > 0x1f ? 0x1f : p; return 0xf;                 /* speed */
    case 0xab: case 0x87: *q = p < 0x20 ? 0x20 : p; return 0xf;      /* tempo */
    case 0x1b: *q = 0x90 | x; return x ? 0xe : -1;                   /* retrig -> E9x */
    case 0x88: *q = 0xe0 | x; return 0xe;                            /* row delay -> EEx */
    }
    return -1;
}

typedef struct { int period, ins, E, q, off; const unsigned char *raw; } cell_t;

/* the original file's cell (p, row, c), or NULL */
static const unsigned char *ocell(const ref_t *r, int p, int row, int c)
{
    if (!r->m || p >= r->m->pat || c >= r->m->chn || row >= 64) return NULL;
    size_t base = !memcmp(r->b + 1080, "FA0", 3) ? 1088 : 1084;   /* Digital Tracker: 4 more bytes after the tag */
    size_t off = base + ((size_t)(p * 64 + row) * r->m->chn + c) * 4;
    return off + 4 <= r->n ? r->b + off : NULL;
}

int mod_save(const struct xmp_module *m, const char *path, const unsigned char *orig, size_t on, int src, char *lost, size_t lostn)
{
    int nch = m->chn > 32 ? 32 : m->chn < 1 ? 1 : m->chn, npat = m->pat - (src == 1 && m->pat > 1), why = 0, xm = src != 2;
    if (m->chn > 32) why |= L_CHN;
    if (m->ins > 31) why |= L_INS;
    ref_t ref; ref_open(&ref, orig, on, "Amiga Protracker/Compatible");
    const struct xmp_module *rm = ref.m;
    int keep_ord = rm && same_ord(m, rm) && ref.n >= 1084;
    if (m->rst > 0 && !keep_ord) why |= L_RST;

    unsigned char ord[128]; int len = 0, maxp = 0;
    for (int i = 0; i < m->len; i++) {
        int o = m->xxo[i];
        if (o == 0xff) { for (int j = i + 1; j < m->len; j++) if (m->xxo[j] < npat) why |= L_SUB; break; }
        if (o == 0xfe || o >= npat) continue;
        if (o > 127 || len == 128) { why |= L_UNUSED; continue; }
        ord[len++] = (unsigned char)o;
        if (o > maxp) maxp = o;
    }
    if (!len) ord[len++] = 0;
    if (npat - 1 > maxp) why |= L_UNUSED;                 /* MOD counts patterns from the order list */

    /* samples: an instrument's middle-C sample; no relative note in MOD, so a tuned sample shifts its notes */
    const struct xmp_sample *smp[31] = { 0 }; int vol[31] = { 0 }, ftn[31] = { 0 }, shift[31] = { 0 }, words[31] = { 0 };
    for (int i = 0; i < 31 && i < m->ins; i++) {
        const struct xmp_instrument *xi = &m->xxi[i];
        if (xi->nsm > 1) why |= L_MULTI;
        if ((xi->aei.flg | xi->pei.flg | xi->fei.flg) & XMP_ENVELOPE_ON) why |= L_ENV;
        if (!xi->nsm) continue;
        const struct xmp_subinstrument *su = &xi->sub[xi->map[60].ins < xi->nsm ? xi->map[60].ins : 0];
        if (su->sid >= m->smp || !m->xxs[su->sid].data) continue;
        const struct xmp_sample *s = smp[i] = &m->xxs[su->sid];
        int c = su->xpo * 128 + su->fin;
        if (c >= -128 && c <= 112 && c % 16 == 0) ftn[i] = c / 16;   /* MOD finetune: 1/8 semitone */
        else {
            shift[i] = (int)floor((c + 64) / 128.0);
            int f = (int)floor((c - shift[i] * 128) / 16.0 + 0.5);
            ftn[i] = f > 7 ? 7 : f;
        }
        vol[i] = vol64(su->vol);
        if (s->flg & (XMP_SAMPLE_16BIT | XMP_SAMPLE_STEREO)) why |= L_DEPTH;
        words[i] = (s->len + 1) / 2;
        if (words[i] > 65535) { words[i] = 65535; why |= L_LONG; }
        if (s->flg & XMP_SAMPLE_LOOP && s->flg & XMP_SAMPLE_LOOP_BIDIR) why |= L_BIDI;
    }

    out_t o = { 0 };
    pname(&o, m->name, 20);
    for (int i = 0; i < 31; i++) {
        const unsigned char *oh = rm && ref.n >= 20 + 30 * 31 ? ref.b + 20 + i * 30 : NULL;   /* untouched: as it was, */
        if (oh && i < m->ins && same_ins(m, rm, i) && (oh[22] << 8 | oh[23]) == words[i]) { put(&o, oh, 30); continue; }   /* unless libxmp cut the sample short */
        const struct xmp_sample *s = smp[i];
        int a = 0, b = 0; if (s) smp_loop(s, &a, &b);
        int ls = a / 2, ll = (b - a) / 2;
        if (ls + ll > words[i]) ll = words[i] - ls;
        if (ll < 1) ls = 0, ll = 1;                       /* ProTracker: length 1 = no loop */
        pstr(&o, i < m->ins ? m->xxi[i].name : "", 22);
        b16(&o, words[i]); p8(&o, ftn[i] & 15); p8(&o, vol[i]);
        b16(&o, ls); b16(&o, ll);
    }
    if (keep_ord) {                                       /* length, restart byte and orders as they were; */
        put(&o, ref.b + 950, 130);                        /* libxmp counts patterns from all 128 order bytes */
        for (int i = 0; i < 128 && ref.b[952 + i] <= 0x7f; i++) if (ref.b[952 + i] > maxp) maxp = ref.b[952 + i];
    }
    else {
        p8(&o, len); p8(&o, 0x7f);                        /* 0x7f: no restart, read as ProTracker */
        for (int i = 0; i < 128; i++) p8(&o, i < len ? ord[i] : 0);
    }
    char magic[5];
    if (nch == 4) snprintf(magic, sizeof magic, "%s", maxp >= 64 ? "M!K!" : "M.K.");
    else snprintf(magic, sizeof magic, nch < 10 ? "%dCHN" : "%dCH", nch);
    if (rm && m->chn == rm->chn && ref.n >= 1084 && memcmp(ref.b + 1080, "FA0", 3) && memcmp(ref.b + 1080, ".M.K", 4))
        put(&o, ref.b + 1080, 4);                         /* the original tag: trackers read quirks from it */
    else put(&o, magic, 4);

    /* patterns 0..maxp, 64 rows of 4-byte cells; a shorter pattern gets D00 on its last row */
    int lastins[32] = { 0 };
    cell_t row[32];
    for (int p = 0; p <= maxp; p++) {
        const struct xmp_pattern *xp = p < npat ? m->xxp[p] : NULL;
        int rows = xp ? (xp->rows > 64 ? 64 : xp->rows) : 64;
        if (xp && xp->rows > 64) why |= L_ROWS;
        for (int r = 0; r < 64; r++) {
            int brk = 0;
            for (int c = 0; c < nch; c++) {
                cell_t *k = &row[c];
                k->period = k->ins = k->off = 0; k->E = -1; k->q = 0; k->raw = NULL;
                if (!xp || r >= rows || c >= m->chn) continue;   /* a 0-channel song still gets one */
                const struct xmp_event *e = &m->xxt[xp->index[c]]->event[r];
                const unsigned char *oc = ocell(&ref, p, r, c);
                if (oc && same_ev(e, ref_ev(rm, p, r, c))) {     /* unchanged: the original bytes (exact period, 8xx) */
                    k->raw = oc;
                    if ((oc[0] & 0xf0) | oc[2] >> 4) lastins[c] = (oc[0] & 0xf0) | oc[2] >> 4;
                    if ((oc[2] & 15) == 0xb || (oc[2] & 15) == 0xd) brk = 1;
                    continue;
                }
                if (e->ins > 31) why |= L_INS; else if (e->ins) k->ins = lastins[c] = e->ins;
                if (e->note >= 1 && e->note <= 120) {
                    int n = e->note + (lastins[c] ? shift[lastins[c] - 1] : 0);
                    if (!(k->period = period_of(n))) why |= L_NOTES;
                    else if (nch == 4 && (n < 49 || n > 84)) why |= L_RANGE;   /* libxmp clamps ProTracker to 3 octaves */
                } else if (e->note == XMP_KEY_OFF || e->note == XMP_KEY_CUT || e->note == XMP_KEY_FADE) k->off = 1;
                if ((e->fxt || e->fxp) && (k->E = mod_fx(e->fxt, e->fxp, xm, &k->q)) < 0) why |= L_FX;
                if (e->vol) {                                 /* no volume column: Cxx when the effect is free */
                    if (k->E < 0) { k->E = 0xc; k->q = e->vol - 1 > 64 ? 64 : e->vol - 1; } else why |= L_VOL;
                } else if (e->f2t || e->f2p) {
                    int q, E = k->E < 0 ? mod_fx(e->f2t, e->f2p, xm, &q) : -1;
                    if (E >= 0) { k->E = E; k->q = q; } else why |= L_VOL;
                }
                if (k->off) { if (k->E < 0) { k->E = 0xc; k->q = 0; } else why |= L_FX; }   /* note off ~ volume 0 */
                if (k->E == 0xb || k->E == 0xd) brk = 1;
            }
            if (xp && r == rows - 1 && rows < 64 && !brk) {
                int c = 0;
                while (c < nch && (row[c].E >= 0 || row[c].raw)) c++;
                if (c < nch) { row[c].E = 0xd; row[c].q = 0; } else why |= L_LEN;
            }
            for (int c = 0; c < nch; c++) {
                cell_t *k = &row[c];
                if (k->raw) { put(&o, k->raw, 4); continue; }
                p8(&o, (k->ins & 0xf0) | (k->period >> 8 & 15)); p8(&o, k->period & 255);
                p8(&o, (k->ins & 15) << 4 | (k->E >= 0 ? k->E : 0)); p8(&o, k->E >= 0 ? k->q : 0);
            }
        }
    }

    /* sample data: signed 8-bit, padded to whole words */
    for (int i = 0; i < 31; i++) {
        const struct xmp_sample *s = smp[i];
        if (!s) continue;
        int st = s->flg & XMP_SAMPLE_STEREO ? 2 : 1, n = words[i] * 2;
        for (int j = 0; j < n; j++) {
            int v = 0;
            if (j < s->len) {
                for (int ch = 0; ch < st; ch++)
                    v += s->flg & XMP_SAMPLE_16BIT ? ((const short *)s->data)[j * st + ch] >> 8 : ((const signed char *)s->data)[j * st + ch];
                v /= st;
            }
            p8(&o, v);
        }
    }

    ref_close(&ref);
    lost_list(lost, lostn, why, lost_name, 16);
    return out_write(&o, path);
}
