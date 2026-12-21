/* xmsave.c - write a libxmp module as FastTracker 2 XM, the inverse of libxmp's XM loader */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmp.h"
#include "xmsave.h"
#include "savebuf.h"

enum { L_FX = 1, L_VOL = 2, L_NOTES = 4, L_CUT = 8, L_CHN = 16, L_INS = 32, L_MULTI = 64, L_PAT = 128, L_ROWS = 256,
       L_PAN = 512, L_ITINS = 1024, L_PITCH = 2048, L_SLOOP = 4096, L_GVOL = 8192, L_ENVPT = 16384, L_STEREO = 32768, L_TEMPO = 65536 };
static const char *lost_name[] = { "effects", "vol fx", "notes", "note cuts", "channels", "instruments", "multi-samples",
                                   "patterns", "long patterns", "channel panning", "NNA/filters", "pitch envelopes",
                                   "sustain loops", "instrument volumes", "envelope points", "stereo samples", "initial tempo" };

/* libxmp effect -> XM effect. libxmp's codes for XM's own effects are XM's numbers (G=0x10 ... X=0x21) */
int xm_fx(int t, int p, int *xt, int *xp)
{
    *xp = p;
    if (t == 0x0e && p >> 4 == 5) { *xt = t; *xp = 0x50 | ((p + 8) & 15); return 1; }   /* the loader stores E5x as x-8 */
    if (t < 16) { *xt = t; return 1; }
    switch (t) {
    case 0x10: case 0x11: case 0x14: case 0x15: case 0x19: case 0x1b: case 0x1d: case 0x21: *xt = t; return 1;
    case 0xa3: *xt = 0x0f; *xp = p > 0x1f ? 0x1f : p; return 1;            /* S3M/IT speed -> Fxx < 20 */
    case 0xab: case 0x87: *xt = 0x0f; *xp = p < 0x20 ? 0x20 : p; return 1; /* tempo -> Fxx >= 20 */
    case 0x8e: *xt = 0x0d; *xp = ((p / 10) << 4) | (p % 10); return 1;     /* IT break (hex) -> FT2 Dxx */
    case 0xb4: *xt = 0x00; return 1;                                        /* S3M arpeggio */
    case 0xac: *xt = 0x04; return 1;                                        /* fine vibrato ~ vibrato */
    case 0x89: *xt = 0x19; return 1;                                        /* IT pan slide */
    case 0x8d: *xt = 0x21; *xp = 0x90 | (p & 15); return 1;                 /* surround: X9x */
    case 0x8f: *xt = 0x21; *xp = 0x9e + (p & 1); return 1;                  /* play forward / reverse: X9E/X9F */
    }
    return 0;
}

/* volume column (libxmp: vol+1, or a command in f2t/f2p) -> XM volume byte */
int xm_vol(int vol, int t, int p)
{
    if (vol) return 0x10 + (vol - 1 > 64 ? 64 : vol - 1);
    switch (t) {
    case 0xa4: return p & 0xf0 ? 0x70 | (p >> 4) : 0x60 | (p & 15);        /* volume slide up/down */
    case 0x0e: return (p >> 4) == 0xb ? 0x80 | (p & 15) : (p >> 4) == 0xa ? 0x90 | (p & 15) : 0;
    case 0x04: return p & 0xf0 ? 0xa0 | (p >> 4) : 0xb0 | (p & 15);        /* vibrato speed / depth */
    case 0x08: return 0xc0 | (p >> 4);                                      /* panning */
    case 0xb5: return p & 0xf0 ? 0xd0 | (p >> 4) : 0xe0 | (p & 15);        /* pan slide */
    case 0x03: return 0xf0 | (p >> 4);                                      /* tone portamento */
    case 0xc0: return 0x70 | (p & 15);  case 0xc1: return 0x60 | (p & 15); /* IT volume column slides */
    case 0xc2: return 0x90 | (p & 15);  case 0xc3: return 0x80 | (p & 15);
    }
    return 0;
}

static int xm_note(int n)
{
    if (n == XMP_KEY_OFF || n == XMP_KEY_CUT || n == XMP_KEY_FADE) return 97;
    return n >= 13 && n <= 108 ? n - 12 : 0;
}

int xm_save(const struct xmp_module *m, const char *path, int linear, int from_xm, char *lost, size_t lostn)
{
    int nch = m->chn > 32 ? 32 : m->chn, npat = m->pat - (from_xm && m->pat > 1), nins = m->ins > 128 ? 128 : m->ins, why = 0;
    if (m->chn > 32) why |= L_CHN;
    if (m->ins > 128) why |= L_INS;
    if (npat > 256) { npat = 256; why |= L_PAT; }       /* from_xm: drop the blank pattern libxmp's XM loader appends */
    for (int c = 0; c < nch && !from_xm; c++)            /* XM has no per-channel panning */
        if (m->xxc[c].pan != 0x80 || m->xxc[c].flg & XMP_CHANNEL_SURROUND) why |= L_PAN;
    unsigned char ord[256]; int len = 0;
    for (int i = 0; i < m->len && len < 256; i++) if (m->xxo[i] < npat) ord[len++] = m->xxo[i];   /* drop S3M/IT +++ / --- markers */
    if (!len) ord[len++] = 0;
    out_t o = { 0 };

    put(&o, "Extended Module: ", 17);
    pstr(&o, m->name, 20);
    p8(&o, 0x1a);
    pstr(&o, "Kollapse", 20);
    p16(&o, 0x0104);
    p32(&o, 276);
    p16(&o, len); p16(&o, m->rst < len ? m->rst : 0); p16(&o, nch); p16(&o, npat); p16(&o, nins);
    int spd = m->spd < 1 ? 1 : m->spd > 31 ? 31 : m->spd, bpm = m->bpm < 32 ? 32 : m->bpm > 255 ? 255 : m->bpm;   /* what FT2 allows */
    if (spd != m->spd || bpm != m->bpm) why |= L_TEMPO;
    p16(&o, linear ? 1 : 0); p16(&o, spd); p16(&o, bpm);
    for (int i = 0; i < 256; i++) p8(&o, i < len ? ord[i] : 0);

    /* patterns: packed cells (flag byte 0x80|present bits, then the present fields) */
    unsigned char *buf = malloc(256 * 32 * 6);
    if (!buf) { free(o.b); return -1; }
    for (int p = 0; p < npat; p++) {
        const struct xmp_pattern *xp = m->xxp[p];
        int rows = xp->rows > 256 ? 256 : xp->rows, n = 0;
        if (xp->rows > 256) why |= L_ROWS;
        for (int r = 0; r < rows; r++)
            for (int c = 0; c < nch; c++) {
                const struct xmp_event *e = &m->xxt[xp->index[c]]->event[r];
                int note = xm_note(e->note), vol = xm_vol(e->vol, e->f2t, e->f2p), ft = 0, fp = 0;
                if ((e->fxt || e->fxp) && !xm_fx(e->fxt, e->fxp, &ft, &fp)) { ft = fp = 0; why |= L_FX; }
                if (!vol && !e->vol && (e->f2t || e->f2p)) why |= L_VOL;
                if (e->note && !note) why |= L_NOTES;
                if (e->note == XMP_KEY_CUT || e->note == XMP_KEY_FADE) why |= L_CUT;   /* XM has only key off */
                int flag = 0x80 | (note ? 1 : 0) | (e->ins ? 2 : 0) | (vol ? 4 : 0) | (ft ? 8 : 0) | (fp ? 16 : 0);
                buf[n++] = flag;
                if (note) buf[n++] = note;
                if (e->ins) buf[n++] = e->ins;
                if (vol) buf[n++] = vol;
                if (ft) buf[n++] = ft;
                if (fp) buf[n++] = fp;
            }
        p32(&o, 9); p8(&o, 0); p16(&o, rows); p16(&o, n);
        put(&o, buf, n);
    }
    free(buf);

    /* instruments + samples */
    for (int i = 0; i < nins; i++) {
        const struct xmp_instrument *xi = &m->xxi[i];
        int nsm = xi->nsm > 16 ? 16 : xi->nsm;
        if (xi->nsm > 16) why |= L_MULTI;
        if (xi->fei.flg & XMP_ENVELOPE_ON) why |= L_PITCH;
        if (xi->aei.npt > 12 || xi->pei.npt > 12) why |= L_ENVPT;
        if (xi->vol && xi->vol != 64) why |= L_GVOL;      /* IT instrument global volume */
        for (int k = 0; k < xi->nsm; k++) {               /* IT-only settings on the samples */
            const struct xmp_subinstrument *su = &xi->sub[k];
            if (su->nna || su->dct || su->ifc & 0x80 || su->ifr & 0x80 || su->rvv) why |= L_ITINS;
            if (su->gvl && su->gvl != 64) why |= L_GVOL;
            if (su->sid < m->smp && m->xxs[su->sid].flg & XMP_SAMPLE_SLOOP) why |= L_SLOOP;
            if (su->sid < m->smp && m->xxs[su->sid].flg & XMP_SAMPLE_STEREO) why |= L_STEREO;
        }
        if (!nsm) { p32(&o, 29); pstr(&o, xi->name, 22); p8(&o, 0); p16(&o, 0); continue; }
        p32(&o, 263); pstr(&o, xi->name, 22); p8(&o, 0); p16(&o, nsm); p32(&o, 40);
        for (int k = 0; k < 96; k++) { int s = xi->map[k + 12].ins; p8(&o, s < nsm ? s : 0); }
        const struct xmp_envelope *env[2] = { &xi->aei, &xi->pei };
        for (int e = 0; e < 2; e++)
            for (int pt = 0; pt < 12; pt++) {
                int on = pt < env[e]->npt;                   /* past 12 points: the first 12 */
                p16(&o, on ? env[e]->data[pt * 2] : 0); p16(&o, on ? env[e]->data[pt * 2 + 1] : 0);
            }
        for (int e = 0; e < 2; e++) p8(&o, env[e]->npt > 12 ? 12 : env[e]->npt);
        for (int e = 0; e < 2; e++) { p8(&o, env[e]->sus); p8(&o, env[e]->lps); p8(&o, env[e]->lpe); }
        p8(&o, xi->aei.flg & 7); p8(&o, xi->pei.flg & 7);
        const struct xmp_subinstrument *s0 = &xi->sub[0];
        p8(&o, s0->vwf); p8(&o, s0->vsw); p8(&o, s0->vde >> 2); p8(&o, s0->vra);
        p16(&o, xi->rls >> 1);
        for (int k = 0; k < 22; k++) p8(&o, 0);
        for (int k = 0; k < nsm; k++) {                  /* sample headers */
            const struct xmp_subinstrument *su = &xi->sub[k];
            const struct xmp_sample *s = su->sid < m->smp ? &m->xxs[su->sid] : NULL;
            int b = s && s->flg & XMP_SAMPLE_16BIT ? 2 : 1, ls = 0, le = 0, loop = s && smp_loop(s, &ls, &le);
            long slen = s && s->data ? (long)s->len * b : 0;
            p32(&o, slen); p32(&o, (long)ls * b); p32(&o, (long)(le - ls) * b);
            p8(&o, vol64(su->vol)); p8(&o, su->fin);
            p8(&o, (loop ? (s->flg & XMP_SAMPLE_LOOP_BIDIR ? 2 : 1) : 0) | (b == 2 ? 0x10 : 0));
            p8(&o, su->pan < 0 ? 128 : su->pan > 255 ? 255 : su->pan); p8(&o, su->xpo); p8(&o, 0);
            pstr(&o, s ? s->name : "", 22);
        }
        for (int k = 0; k < nsm; k++) {                  /* sample data, delta-encoded */
            const struct xmp_subinstrument *su = &xi->sub[k];
            const struct xmp_sample *s = su->sid < m->smp ? &m->xxs[su->sid] : NULL;
            if (!s || !s->data) continue;
            int old = 0, st = s->flg & XMP_SAMPLE_STEREO ? 2 : 1;   /* XM samples are mono: stereo is mixed down */
            if (s->flg & XMP_SAMPLE_16BIT)
                for (int j = 0; j < s->len; j++) { const short *d = (const short *)s->data + j * st; int v = st == 2 ? (d[0] + d[1]) / 2 : d[0]; p16(&o, v - old); old = v; }
            else
                for (int j = 0; j < s->len; j++) { const signed char *d = (const signed char *)s->data + j * st; int v = st == 2 ? (d[0] + d[1]) / 2 : d[0]; p8(&o, v - old); old = v; }
        }
    }
    lost_list(lost, lostn, why, lost_name, 17);
    return out_write(&o, path);
}
