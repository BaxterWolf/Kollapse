/* itsave.c - write a libxmp module as Impulse Tracker IT, the inverse of libxmp's IT loader.
   libxmp doesn't keep sample sustain loops, pitch-pan separation or MIDI settings, so those aren't written. */
#include "xmp.h"
#include "itsave.h"
#include "savebuf.h"

enum { L_FX = 1, L_VOLCMD = 2, L_CHN = 4, L_INS = 8, L_SMP = 16, L_SLOOP = 32 };
static const char *lost_name[] = { "effects", "vol fx", "channels", "instruments", "samples", "sustain loops" };

/* libxmp effect -> IT effect number + param; 0 if IT has none.
   xm: XM/MOD-style codes. it: the song is an IT (keeps IT scales). old: IT "old effects" flag */
static int it_fx(int t, int p, int xm, int it, int old, int *E, int *q)
{
    int x = p & 15, L = 0;
    *q = p;
    switch (t) {
    case 0x00: if (!p) return 0; L = 'J'; break;                     /* XM arpeggio */
    case 0xb4: L = 'J'; break;
    case 0x0f: L = p < 0x20 ? 'A' : 'T'; break;                      /* XM speed / tempo */
    case 0xa3: L = 'A'; break;
    case 0xab: case 0x87: L = 'T'; break;
    case 0x0b: L = 'B'; break;
    case 0x0d: L = 'C'; *q = (p >> 4) * 10 + x; break;               /* decimal-coded -> IT's hex row */
    case 0x8e: L = 'C'; break;
    case 0x0a: case 0xa4: L = 'D'; break;
    case 0x02: L = 'E'; if (xm && p >= 0xe0) *q = 0xdf; break;      /* IT E/F >= E0 mean fine slides */
    case 0x01: L = 'F'; if (xm && p >= 0xe0) *q = 0xdf; break;
    case 0x21:                                                        /* XM extra fine portamento */
        if (!x || ((p >> 4) != 1 && (p >> 4) != 2)) return 0;
        L = (p >> 4) == 1 ? 'F' : 'E'; *q = 0xe0 | x; break;
    case 0x03: L = 'G'; break;
    case 0x04: L = 'H'; break;
    case 0x1d: L = 'I'; if (old && p >> 4 && x) *q = ((p >> 4) - 1) << 4 | (x - 1); break;   /* undo the loader's +1 */
    case 0x06: L = 'K'; break;
    case 0x05: L = 'L'; break;
    case 0x80: L = 'M'; break;
    case 0x81: L = 'N'; break;
    case 0x09: L = 'O'; break;
    case 0x89: L = 'P'; break;
    case 0x19: L = 'P'; *q = (p << 4 | p >> 4) & 0xff; break;        /* XM pan slide: IT swaps the nibbles */
    case 0x1b: L = 'Q'; break;
    case 0x07: L = 'R'; break;
    case 0xac: L = 'U'; break;
    case 0x10: L = 'V'; if (!it) *q = p * 2 > 0x80 ? 0x80 : p * 2; break;   /* global volume 0-64 -> 0-128 */
    case 0x11: L = 'W'; break;
    case 0x08: L = 'X'; break;
    case 0x8a: L = 'Y'; break;
    case 0xbe: L = 'Z'; break;
    case 0xbf: *E = 28; return 1;                                     /* smooth macro (\) */
    case 0x8d: L = 'S'; *q = 0x90 | (p & 1); break;                  /* surround */
    case 0x8f: L = 'S'; *q = 0x9e + (p & 1); break;                  /* play forward / reverse */
    case 0x8b: L = 'S'; *q = 0x50 | x; break;                        /* panbrello waveform */
    case 0x83: L = 'S'; *q = 0x70 | x; break;                        /* instrument functions */
    case 0x8c: L = 'S'; *q = 0xa0 | x; break;                        /* high offset */
    case 0x88: L = 'S'; *q = 0xe0 | x; break;                        /* row delay */
    case 0xbd: L = 'S'; *q = 0xf0 | x; break;                        /* macro select */
    case 0x0e:
        switch (p >> 4) {
        case 0x1: if (!x) return 0; L = 'F'; *q = 0xf0 | x; break;   /* fine porta */
        case 0x2: if (!x) return 0; L = 'E'; *q = 0xf0 | x; break;
        case 0x3: L = 'S'; *q = 0x10 | x; break;                     /* glissando */
        case 0x4: L = 'S'; *q = 0x30 | x; break;                     /* vibrato waveform */
        case 0x6: L = 'S'; *q = 0xb0 | x; break;                     /* pattern loop */
        case 0x7: L = 'S'; *q = 0x40 | x; break;                     /* tremolo waveform */
        case 0x8: L = 'S'; *q = 0x80 | x; break;                     /* pan */
        case 0x9: L = 'Q'; *q = x; break;                            /* retrig */
        case 0xa: if (!x) return 0; L = 'D'; *q = (x << 4) | 15; break;   /* fine volume slides */
        case 0xb: if (!x) return 0; L = 'D'; *q = 0xf0 | x; break;
        case 0xc: L = 'S'; *q = 0xc0 | x; break;                     /* note cut */
        case 0xd: L = 'S'; *q = 0xd0 | x; break;                     /* note delay */
        case 0xe: L = 'S'; *q = (it ? 0x60 : 0xe0) | x; break;       /* IT's S6x here; XM/S3M row delay is SEx */
        default: return 0;                                            /* finetune: IT has none */
        }
        break;
    default: return 0;
    }
    *E = L - 'A' + 1;
    return 1;
}

/* volume column -> IT volume byte (0-212), -1 if IT can't hold it */
static int it_vol(int vol, int t, int p)
{
    static const int gval[10] = { 0x00, 0x01, 0x04, 0x08, 0x10, 0x20, 0x40, 0x60, 0x80, 0xff };
    if (vol) return vol - 1 > 64 ? 64 : vol - 1;
    int x = p & 15, hi = p >> 4;
    switch (t) {
    case 0xc2: return 65 + (p > 9 ? 9 : p);                          /* fine volume up / down */
    case 0xc3: return 75 + (p > 9 ? 9 : p);
    case 0xc0: return 85 + (p > 9 ? 9 : p);                          /* volume up / down */
    case 0xc1: return 95 + (p > 9 ? 9 : p);
    case 0x02: return 105 + (p >> 2 > 9 ? 9 : p >> 2);               /* portamento down / up */
    case 0x01: return 115 + (p >> 2 > 9 ? 9 : p >> 2);
    case 0x08: return p >= 0xff ? 192 : 128 + (p >> 2);              /* pan */
    case 0x03: {                                                      /* tone portamento: nearest of IT's ten */
        int best = 0;
        for (int i = 1; i < 10; i++) if (abs(gval[i] - p) < abs(gval[best] - p)) best = i;
        return 193 + best;
    }
    case 0x04: return x ? 203 + (x > 9 ? 9 : x) : -1;                /* vibrato depth (IT has no speed here) */
    case 0xa4: return hi ? 85 + (hi > 9 ? 9 : hi) : 95 + (x > 9 ? 9 : x);   /* XM volume slide */
    case 0x0e:                                                        /* XM fine volume slides */
        if (hi == 0xa) return 65 + (x > 9 ? 9 : x);
        if (hi == 0xb) return 75 + (x > 9 ? 9 : x);
        return -1;
    }
    return -1;
}

static void env(out_t *o, const struct xmp_envelope *e, int kind)   /* kind 0 volume, 1 pan, 2 pitch / filter */
{
    int n = e->npt > 25 ? 25 : e->npt < 0 ? 0 : e->npt, flt = kind == 2 && e->flg & XMP_ENVELOPE_FLT;
    p8(o, (e->flg & XMP_ENVELOPE_ON ? 1 : 0) | (e->flg & XMP_ENVELOPE_LOOP ? 2 : 0) | (e->flg & XMP_ENVELOPE_SUS ? 4 : 0) |
          (e->flg & XMP_ENVELOPE_CARRY ? 8 : 0) | (flt ? 0x80 : 0));
    p8(o, n); p8(o, e->lps); p8(o, e->lpe);
    p8(o, e->sus); p8(o, e->flg & XMP_ENVELOPE_SLOOP ? e->sue : e->sus);   /* an XM sustain point is a 1-point loop */
    for (int i = 0; i < 25; i++) {
        int x = i < n ? e->data[i * 2] : 0, y = i < n ? e->data[i * 2 + 1] : 0;
        /* undo libxmp's offsets; pan is offset only when the envelope is on */
        if (i < n) y = kind == 0 ? y : kind == 1 ? y - (e->flg & XMP_ENVELOPE_ON ? 32 : 0) : flt ? y / 4 - 32 : y / 50;
        p8(o, y < -128 ? -128 : y > 127 ? 127 : y); p16(o, x);
    }
    p8(o, 0);
}

typedef struct { int note, ins, vol, E, q; } cell_t;     /* note/vol -1 = none, E 0 = none */
typedef struct { unsigned char m, note, ins, vol, fx, prm; } raw_t;   /* a stored cell, last-value shortcuts resolved */

/* the original patterns, unpacked: raw[p] is rows[p] x 64 cells */
static raw_t **unpack(const unsigned char *b, size_t n, size_t tab, int npat, int *rows)
{
    raw_t **raw = calloc(npat + 1, sizeof *raw);
    for (int p = 0; raw && p < npat; p++) {
        size_t off = rd32(b + tab + 4 * p), pos = off + 8, end;
        rows[p] = 64;
        if (!off || !fits(off, 8, n)) { raw[p] = calloc(64 * 64, sizeof **raw); continue; }
        rows[p] = rd16(b + off + 2);
        if (rows[p] < 1 || rows[p] > 1024) rows[p] = 64;
        raw[p] = calloc((size_t)rows[p] * 64, sizeof **raw);
        end = pos + rd16(b + off); if (end > n) end = n;
        unsigned char mask[64] = { 0 }; raw_t last[64]; memset(last, 0, sizeof last);
        for (int r = 0; r < rows[p] && pos < end; ) {
            int x = b[pos++];
            if (!x) { r++; continue; }
            int c = (x - 1) & 63;
            if (x & 0x80) { if (pos >= end) break; mask[c] = b[pos++]; }
            raw_t *k = &raw[p][r * 64 + c];
            if (mask[c] & 1 && pos < end) last[c].note = b[pos++];
            if (mask[c] & 2 && pos < end) last[c].ins = b[pos++];
            if (mask[c] & 4 && pos < end) last[c].vol = b[pos++];
            if (mask[c] & 8 && pos + 2 <= end) { last[c].fx = b[pos++]; last[c].prm = b[pos++]; }
            k->m = (mask[c] & 0x11 ? 1 : 0) | (mask[c] & 0x22 ? 2 : 0) | (mask[c] & 0x44 ? 4 : 0) | (mask[c] & 0x88 ? 8 : 0);
            k->note = last[c].note; k->ins = last[c].ins; k->vol = last[c].vol; k->fx = last[c].fx; k->prm = last[c].prm;
        }
    }
    return raw;
}
static const struct xmp_subinstrument *sub_of(const struct xmp_module *m, int i)   /* whatever plays sample i */
{
    for (int a = 0; a < m->ins; a++)
        for (int b = 0; b < m->xxi[a].nsm; b++) if (m->xxi[a].sub[b].sid == i) return &m->xxi[a].sub[b];
    return NULL;
}

int it_save(const struct xmp_module *m, const char *path, const unsigned char *orig, size_t on, int src, int linear,
            int mix, int mono, const char *msg, char *lost, size_t lostn)
{
    int nch = m->chn > 64 ? 64 : m->chn, npat = m->pat - (src == 1 && m->pat > 1), why = 0;
    int nins = m->ins > 255 ? 255 : m->ins, nsmp = m->smp > 255 ? 255 : m->smp;
    if (npat > 255) npat = 255;
    if (m->chn > 64) why |= L_CHN;
    if (m->ins > 255) why |= L_INS;
    if (m->smp > 255) why |= L_SMP;
    ref_t ref; ref_open(&ref, orig, on, "Impulse Tracker");
    const struct xmp_module *rm = ref.m;
    const unsigned char *head = rm && on >= 192 ? orig : NULL;
    int o_ord = head ? rd16(orig + 32) : 0, o_ins = head ? rd16(orig + 34) : 0, o_smp = head ? rd16(orig + 36) : 0, o_pat = head ? rd16(orig + 38) : 0;
    size_t o_tab = 192 + o_ord;                           /* offsets of instruments, samples, patterns */
    if (head && o_tab + 4 * (o_ins + o_smp + o_pat) > on) head = NULL, rm = NULL;
    int o_rows[256] = { 0 };
    raw_t **raw = head && o_pat <= 255 ? unpack(orig, on, o_tab + 4 * (o_ins + o_smp), o_pat, o_rows) : NULL;
    int it = head != NULL, xm = src != 2;
    int hflags = it ? head[44] | head[45] << 8 : 0;
    int smode = it && !(hflags & 4), old = it && hflags & 0x10;  /* keep sample mode and old effects: they change playback */
    int flags = it ? hflags & ~0x80 : (mono ? 0 : 1) | 4 | (linear ? 8 : 0);  /* no embedded MIDI config */
    if (nins == 0 && !it) smode = 1, flags &= ~4;

    unsigned char ord[256]; int len = 0;
    for (int i = 0; i < m->len && len < 255; i++) if (m->xxo[i] < npat || m->xxo[i] >= 0xfe) ord[len++] = m->xxo[i];
    if (!len) ord[len++] = 0;
    if (ord[len - 1] != 0xff) ord[len++] = 0xff;
    if (head && same_ord(m, rm) && o_ord <= 256) { memcpy(ord, orig + 192, o_ord); len = o_ord; }   /* as it was */

    int msglen = 0;
    if (msg) for (const char *c = msg; *c && msglen < 8000; c++) msglen++;
    if (msglen) msglen++;                                 /* with its NUL */

    out_t o = { 0 };
    put(&o, "IMPM", 4); pstr(&o, m->name, 26);
    p8(&o, it ? head[30] : 4); p8(&o, it ? head[31] : 16);
    p16(&o, len); p16(&o, smode ? 0 : nins); p16(&o, nsmp); p16(&o, npat);
    p16(&o, it ? head[40] | head[41] << 8 : 0x0214);
    p16(&o, smode ? (it ? head[42] | head[43] << 8 : 0x0100) : 0x0214);
    p16(&o, flags);
    p16(&o, msglen ? 1 : 0);
    p8(&o, it ? head[48] : (m->gvl * 2 > 128 ? 128 : m->gvl * 2));
    p8(&o, it ? head[49] : mix < 0 ? 48 : mix > 128 ? 128 : mix);   /* mix volume */
    p8(&o, m->spd); p8(&o, m->bpm);
    p8(&o, it ? head[52] : 128); p8(&o, it ? head[53] : 0);
    p16(&o, msglen);
    size_t msgofs_at = o.n; p32(&o, 0); p32(&o, 0);
    if (head && same_chn(m, rm)) put(&o, orig + 64, 128);   /* channel pans and volumes as they were */
    else for (int c = 0; c < 128; c++) {
        const struct xmp_channel *x = &m->xxc[c & 63];
        if (c >= 64) { p8(&o, it ? vol64(x->vol) : 64); continue; }
        int v = x->flg & XMP_CHANNEL_SURROUND ? 100 : (x->pan + 2) >> 2 > 64 ? 64 : (x->pan + 2) >> 2;
        p8(&o, c < nch ? v | (x->flg & XMP_CHANNEL_MUTE ? 0x80 : 0) : 0x80 | 32);
    }
    put(&o, ord, len);
    size_t pp_ins = o.n; for (int i = 0; i < (smode ? 0 : nins); i++) p32(&o, 0);
    size_t pp_smp = o.n; for (int i = 0; i < nsmp; i++) p32(&o, 0);
    size_t pp_pat = o.n; for (int i = 0; i < npat; i++) p32(&o, 0);
    if (msglen) {
        set32(&o, msgofs_at, (long)o.n);
        for (int i = 0; i < msglen - 1; i++) p8(&o, msg[i] == '\n' ? '\r' : msg[i]);
        p8(&o, 0);
    }

    /* instruments */
    for (int i = 0; i < (smode ? 0 : nins); i++) {
        const struct xmp_instrument *xi = &m->xxi[i];
        const struct xmp_subinstrument *s0 = xi->nsm > 0 ? &xi->sub[0] : NULL;
        set32(&o, pp_ins + 4 * i, (long)o.n);
        size_t at = head && rd16(orig + 42) >= 0x200 && i < o_ins ? rd32(orig + o_tab + 4 * i) : 0;
        if (at && fits(at, 554, on) && same_ins(m, rm, i)) { put(&o, orig + at, 554); continue; }   /* untouched: as it was */
        put(&o, "IMPI", 4); pstr(&o, "", 12); p8(&o, 0);
        p8(&o, s0 ? s0->nna : 0); p8(&o, s0 ? s0->dct : 0);
        p8(&o, s0 ? (s0->dca == 2 ? 1 : s0->dca == 3 ? 2 : 0) : 0);
        p16(&o, xi->rls >> 6 > 1024 ? 1024 : xi->rls >> 6);
        p8(&o, 0); p8(&o, 60);                            /* pitch-pan separation off, centre C-5 */
        p8(&o, it ? (xi->vol * 2 > 128 ? 128 : xi->vol * 2) : 128);
        p8(&o, it && s0 && s0->pan >= 0 ? (s0->pan / 4 > 64 ? 64 : s0->pan / 4) : 0x80 | 32);
        p8(&o, s0 ? s0->rvv & 0xff : 0); p8(&o, s0 ? (s0->rvv >> 8) & 0xff : 0);
        p16(&o, 0); p8(&o, xi->nsm); p8(&o, 0);
        pstr(&o, xi->name, 26);
        p8(&o, s0 ? s0->ifc : 0); p8(&o, s0 ? s0->ifr : 0);
        p8(&o, 0); p8(&o, 0xff); p16(&o, 0xffff);       /* no MIDI */
        for (int j = 0; j < 120; j++) {
            int note = j + xi->map[j].xpo, k = xi->map[j].ins;
            p8(&o, note < 0 ? 0 : note > 119 ? 119 : note);
            p8(&o, k < xi->nsm && xi->sub[k].sid < nsmp ? xi->sub[k].sid + 1 : 0);
        }
        env(&o, &xi->aei, 0); env(&o, &xi->pei, 1); env(&o, &xi->fei, 2);
        p32(&o, 0);
    }

    /* sample headers; the data pointers are patched once it is placed */
    size_t smp_at[255];
    for (int i = 0; i < nsmp; i++) {
        const struct xmp_sample *s = &m->xxs[i];
        const struct xmp_subinstrument *su = NULL;
        for (int a = 0; a < m->ins && !su; a++)          /* volume, pitch, vibrato live on whatever plays it */
            for (int b = 0; b < m->xxi[a].nsm; b++) if (m->xxi[a].sub[b].sid == i) { su = &m->xxi[a].sub[b]; break; }
        int has = s->data && s->len > 1, ls = 0, le = 0, loop = has && smp_loop(s, &ls, &le);   /* IT readers skip 0-1 frame samples */
        if (s->flg & XMP_SAMPLE_SLOOP) why |= L_SLOOP;
        int pan = su && su->pan >= 0 ? 0x80 | (su->pan / 4 > 64 ? 64 : su->pan / 4) : 0;   /* per sample: overrides the instrument's */
        int vir = su ? 255 - su->vsw * 2 : 0;
        set32(&o, pp_smp + 4 * i, (long)o.n);
        smp_at[i] = o.n;
        size_t at = head && i < o_smp ? rd32(orig + o_tab + 4 * o_ins + 4 * i) : 0;
        if (at && fits(at, 80, on) && same_smp(m, rm, i) && rd32(orig + at + 48) == (unsigned long)(has ? s->len : 0)) {   /* untouched: the original header, if its length is what gets written */
            const struct xmp_subinstrument *rs = sub_of(rm, i);
            unsigned char h[80]; memcpy(h, orig + at, 80);
            if (su && rs) {                               /* with what was edited on the sample page */
                if (su->vol != rs->vol) h[19] = vol64(su->vol);
                if (su->gvl != rs->gvl) h[17] = vol64(su->gvl);
                if (su->pan != rs->pan) h[47] = (unsigned char)pan;
                if (su->xpo != rs->xpo || su->fin != rs->fin) { long c5 = c2spd_of(su->xpo * 128 + su->fin, 9999999); h[60] = c5; h[61] = c5 >> 8; h[62] = c5 >> 16; h[63] = c5 >> 24; }
                if (su->vra != rs->vra || su->vde != rs->vde || su->vsw != rs->vsw || su->vwf != rs->vwf) {
                    h[76] = su->vra; h[77] = su->vde >> 1 > 64 ? 64 : su->vde >> 1; h[78] = vir < 0 ? 0 : vir > 255 ? 255 : vir; h[79] = su->vwf; }
            }
            h[18] &= ~0x08; h[46] = 1;                    /* written uncompressed and signed */
            put(&o, h, 80);
            if (s->flg & XMP_SAMPLE_SLOOP) why &= ~L_SLOOP;   /* kept: it came from the original */
            continue;
        }
        put(&o, "IMPS", 4); pstr(&o, "", 12); p8(&o, 0);
        p8(&o, it && su ? vol64(su->gvl) : 64);
        p8(&o, (has ? 1 : 0) | (s->flg & XMP_SAMPLE_16BIT ? 2 : 0) | (s->flg & XMP_SAMPLE_STEREO ? 4 : 0) |
               (loop ? 0x10 : 0) | (loop && s->flg & XMP_SAMPLE_LOOP_BIDIR ? 0x40 : 0));
        p8(&o, su ? vol64(su->vol) : 64);
        pstr(&o, smode && i < m->ins ? m->xxi[i].name : s->name, 26);
        p8(&o, 1); p8(&o, pan);                           /* signed data */
        p32(&o, has ? s->len : 0); p32(&o, ls); p32(&o, le);
        p32(&o, su ? c2spd_of(su->xpo * 128 + su->fin, 9999999) : 8363);
        p32(&o, 0); p32(&o, 0); p32(&o, 0);              /* sustain loop, data pointer */
        p8(&o, su ? su->vra : 0); p8(&o, su ? (su->vde >> 1 > 64 ? 64 : su->vde >> 1) : 0);
        p8(&o, vir < 0 ? 0 : vir > 255 ? 255 : vir); p8(&o, su ? su->vwf : 0);
    }

    /* patterns: channel byte with "mask follows", mask, then the fields it names */
    cell_t cell;
    int nidx = smode ? nsmp : nins;
    for (int p = 0; p < npat; p++) {
        const struct xmp_pattern *xp = m->xxp[p];
        int rows = xp->rows > 1024 ? 1024 : xp->rows;
        set32(&o, pp_pat + 4 * p, (long)o.n);
        size_t start = o.n;
        p16(&o, 0); p16(&o, rows); p32(&o, 0);
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < nch; c++) {
                const struct xmp_event *e = &m->xxt[xp->index[c]]->event[r];
                cell_t *k = &cell;
                k->note = -1; k->ins = 0; k->E = 0;
                if (raw && p < o_pat && r < o_rows[p] && same_ev(e, ref_ev(rm, p, r, c))) {   /* unchanged: the original bytes */
                    const raw_t *x = &raw[p][r * 64 + c];
                    if (!x->m && p == 0 && r == 0 && c == nch - 1) { p8(&o, (c + 1) | 0x80); p8(&o, 0); continue; }
                    if (!x->m) continue;
                    p8(&o, (c + 1) | 0x80); p8(&o, x->m);
                    if (x->m & 1) p8(&o, x->note);
                    if (x->m & 2) p8(&o, x->ins);
                    if (x->m & 4) p8(&o, x->vol);
                    if (x->m & 8) { p8(&o, x->fx); p8(&o, x->prm); }
                    continue;
                }
                if (e->note == XMP_KEY_OFF) k->note = 255;
                else if (e->note == XMP_KEY_CUT) k->note = 254;
                else if (e->note == XMP_KEY_FADE) k->note = 253;
                else if (e->note >= 1 && e->note <= 120) k->note = e->note - 1;
                if (e->ins && e->ins <= nidx) k->ins = e->ins; else if (e->ins) why |= L_INS;
                k->vol = e->vol ? it_vol(e->vol, 0, 0) : -1;
                if (e->fxt == 0x0c) {                         /* XM set volume: IT keeps it in the volume column */
                    if (k->vol < 0) k->vol = e->fxp > 64 ? 64 : e->fxp; else why |= L_FX;
                } else if (e->fxt == 0x14 && !e->fxp && k->note < 0) {
                    k->note = 255;                            /* XM K00: key off now */
                } else if ((e->fxt || e->fxp) && !it_fx(e->fxt, e->fxp, xm, it, old, &k->E, &k->q)) why |= L_FX;
                if (!e->vol && (e->f2t || e->f2p)) {          /* volume-column command */
                    int v = it_vol(0, e->f2t, e->f2p), E, q;
                    if (v >= 0) k->vol = v;
                    else if (!k->E && it_fx(e->f2t, e->f2p, xm, it, old, &E, &q)) { k->E = E; k->q = q; }
                    else why |= L_VOLCMD;
                }
                int mask = (k->note >= 0 ? 1 : 0) | (k->ins ? 2 : 0) | (k->vol >= 0 ? 4 : 0) | (k->E ? 8 : 0);
                if (!mask && p == 0 && r == 0 && c == nch - 1) { p8(&o, (c + 1) | 0x80); p8(&o, 0); continue; }
                if (!mask) continue;                      /* above: IT has no channel count, readers take the last channel seen */
                p8(&o, (c + 1) | 0x80); p8(&o, mask);
                if (mask & 1) p8(&o, k->note);
                if (mask & 2) p8(&o, k->ins);
                if (mask & 4) p8(&o, k->vol);
                if (mask & 8) { p8(&o, k->E); p8(&o, k->q); }
            }
            p8(&o, 0);
        }
        set16(&o, start, (int)(o.n - start - 8));
    }

    /* sample data: signed, stereo as left then right */
    for (int i = 0; i < nsmp; i++) {
        const struct xmp_sample *s = &m->xxs[i];
        if (!s->data || s->len <= 1) continue;
        set32(&o, smp_at[i] + 72, (long)o.n);
        int st = s->flg & XMP_SAMPLE_STEREO ? 2 : 1;
        for (int ch = 0; ch < st; ch++)
            for (int j = 0; j < s->len; j++) {
                if (s->flg & XMP_SAMPLE_16BIT) p16(&o, ((const short *)s->data)[j * st + ch]);
                else p8(&o, ((const signed char *)s->data)[j * st + ch]);
            }
    }

    for (int p = 0; raw && p < o_pat; p++) free(raw[p]);
    free(raw); ref_close(&ref);
    lost_list(lost, lostn, why, lost_name, 6);
    return out_write(&o, path);
}
