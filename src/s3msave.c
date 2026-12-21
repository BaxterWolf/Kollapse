/* s3msave.c - write a libxmp module as Scream Tracker 3 S3M, the inverse of libxmp's S3M loader.
   From XM/IT: one sample per instrument, no envelopes, 64-row patterns, volume column 0-64. */
#include "xmp.h"
#include "s3msave.h"
#include "savebuf.h"

enum { L_FX = 1, L_VOLCMD = 2, L_ROWS = 4, L_NOTES = 8, L_CHN = 16, L_INS = 32, L_ENV = 64, L_MULTI = 128, L_BIDI = 256, L_LEN = 512 };
static const char *lost_name[] = { "effects", "vol fx", "long patterns", "low notes", "channels",
                                   "instruments", "envelopes", "multi-samples", "ping-pong loops", "pattern ends" };

/* libxmp effect -> S3M letter + param; 0 if S3M has none. xm: XM/MOD-style codes, not S3M/IT ones */
static int s3m_fx(int t, int p, int xm, int *L, int *q)
{
    int x = p & 15;
    *q = p;
    switch (t) {
    case 0x00: if (!p) return 0; *L = 'J'; break;                    /* XM arpeggio */
    case 0xb4: *L = 'J'; break;
    case 0x0f: *L = p < 0x20 ? 'A' : 'T'; break;                     /* XM speed / tempo */
    case 0xa3: *L = 'A'; break;
    case 0xab: case 0x87: *L = 'T'; break;
    case 0x0b: *L = 'B'; break;
    case 0x0d: *L = 'C'; break;
    case 0x8e: *L = 'C'; *q = ((p / 10) << 4) | (p % 10); break;     /* IT break is hex, S3M decimal */
    case 0x0a: case 0xa4: *L = 'D'; break;
    case 0x02: *L = 'E'; if (xm && p >= 0xe0) *q = 0xdf; break;     /* S3M E/F >= E0 mean fine slides */
    case 0x01: *L = 'F'; if (xm && p >= 0xe0) *q = 0xdf; break;
    case 0x03: *L = 'G'; break;
    case 0x04: *L = 'H'; break;
    case 0x1d: *L = 'I'; break;
    case 0x06: *L = 'K'; break;
    case 0x05: *L = 'L'; break;
    case 0x09: *L = 'O'; break;
    case 0x1b: *L = 'Q'; break;
    case 0x07: *L = 'R'; break;
    case 0xac: *L = 'U'; break;
    case 0x10: *L = 'V'; break;
    case 0x11: *L = 'W'; break;
    case 0x08: *L = 'X'; *q = p >> 1; break;
    case 0x8d: *L = 'X'; *q = 0xa4; break;                           /* surround */
    case 0x88: *L = 'S'; *q = 0xe0 | x; break;                       /* row delay */
    case 0xc0: if (!x) return 0; *L = 'D'; *q = x << 4; break;       /* IT volume column slides */
    case 0xc1: if (!x) return 0; *L = 'D'; *q = x; break;
    case 0xc2: if (!x) return 0; *L = 'D'; *q = (x << 4) | 15; break;
    case 0xc3: if (!x) return 0; *L = 'D'; *q = 0xf0 | x; break;
    case 0x0e:
        switch (p >> 4) {
        case 0x1: if (!x) return 0; *L = 'F'; *q = 0xf0 | x; break;  /* fine porta */
        case 0x2: if (!x) return 0; *L = 'E'; *q = 0xf0 | x; break;
        case 0x3: *L = 'S'; *q = 0x10 | x; break;                    /* glissando */
        case 0x4: *L = 'S'; *q = 0x30 | x; break;                    /* vibrato waveform */
        case 0x5: *L = 'S'; *q = 0x20 | ((x + 8) & 15); break;       /* finetune */
        case 0x6: *L = 'S'; *q = 0xb0 | x; break;                    /* pattern loop */
        case 0x7: *L = 'S'; *q = 0x40 | x; break;                    /* tremolo waveform */
        case 0x8: *L = 'S'; *q = 0x80 | x; break;                    /* pan */
        case 0x9: *L = 'Q'; *q = x; break;                           /* retrig */
        case 0xa: if (!x) return 0; *L = 'D'; *q = (x << 4) | 15; break;   /* fine volume slides */
        case 0xb: if (!x) return 0; *L = 'D'; *q = 0xf0 | x; break;
        case 0xc: *L = 'S'; *q = 0xc0 | x; break;                    /* note cut */
        case 0xd: *L = 'S'; *q = 0xd0 | x; break;                    /* note delay */
        case 0xe: *L = 'S'; *q = 0xe0 | x; break;                    /* pattern delay */
        default: return 0;
        }
        break;
    default: return 0;
    }
    return 1;
}

typedef struct { unsigned char f, note, ins, vol, fx, prm; } raw_t;   /* a cell as stored: f = what follows */
typedef struct { int note, ins, vol, L, q; const raw_t *raw; } cell_t;   /* note/vol 255 = none, L 0 = none */

int s3m_save(const struct xmp_module *m, const char *path, const unsigned char *orig, size_t on, int src, int mix, int mono,
             char *lost, size_t lostn)
{
    int nch = m->chn > 32 ? 32 : m->chn, npat = m->pat - (src == 1 && m->pat > 1), nins = m->ins > 99 ? 99 : m->ins, why = 0;
    if (npat > 255) npat = 255;
    if (npat < 1) npat = 1;                               /* libxmp won't read an S3M without one: write it empty */
    if (m->chn > 32) why |= L_CHN;
    if (m->ins > 99) why |= L_INS;
    int xm = src != 2, toobig = 0;                                    /* XM/MOD-style codes: E/F >= E0 are plain slides */
    ref_t ref; ref_open(&ref, orig, on, "Scream Tracker 3");
    const struct xmp_module *rm = ref.m;
    const unsigned char *head = rm && on >= 96 ? orig : NULL;
    int o_ord = head ? rd16(orig + 32) : 0, o_ins = head ? rd16(orig + 34) : 0, o_pat = head ? rd16(orig + 36) : 0;
    size_t o_tab = 96 + o_ord;                            /* parapointer tables, then the pan table */
    if (head && o_tab + 2 * (o_ins + o_pat) + 32 > on) head = NULL, rm = NULL;
    int keep_ord = head && same_ord(m, rm) && o_ord <= 256, keep_chn = head && same_chn(m, rm);
    raw_t *raw = head ? calloc((size_t)o_pat * 64 * 32 + 1, sizeof *raw) : NULL;   /* the original patterns, unpacked */
    for (int p = 0; raw && p < o_pat; p++) {
        size_t off = (size_t)rd16(orig + o_tab + 2 * o_ins + 2 * p) * 16, pos = off + 2, end;
        if (!off || off + 2 > on) continue;
        end = off + rd16(orig + off); if (end > on) end = on;
        for (int r = 0; r < 64 && pos < end; ) {
            int b = orig[pos++];
            if (!b) { r++; continue; }
            raw_t *x = &raw[((size_t)p * 64 + r) * 32 + (b & 31)];
            x->f = b & 0xe0;
            if (b & 0x20 && pos + 2 <= end) { x->note = orig[pos++]; x->ins = orig[pos++]; }
            if (b & 0x40 && pos < end) x->vol = orig[pos++];
            if (b & 0x80 && pos + 2 <= end) { x->fx = orig[pos++]; x->prm = orig[pos++]; }
        }
    }

    unsigned char ord[256]; int len = 0, real = 0;
    for (int i = 0; i < m->len && len < 252; i++)        /* +++ skip markers and --- subsong ends stay */
        if (m->xxo[i] < npat || m->xxo[i] >= 0xfe) real |= (ord[len++] = m->xxo[i]) < 0xfe;
    if (!real) ord[len++] = 0;                            /* libxmp counts patterns from the orders; 255 at most */
    if (ord[len - 1] != 0xff) ord[len++] = 0xff;
    if (len & 1) ord[len++] = 0xff;                       /* ST3 keeps the order count even */
    if (keep_ord) { memcpy(ord, orig + 96, o_ord); len = o_ord; }

    out_t o = { 0 };
    pname(&o, m->name, 28); p8(&o, 0x1a); p8(&o, 0x10); p16(&o, 0);
    p16(&o, len); p16(&o, nins); p16(&o, npat);
    p16(&o, head ? head[38] | head[39] << 8 : 0);         /* flags */
    p16(&o, head ? head[40] | head[41] << 8 : 0x1320);    /* tracker: ST3.20 unless it already was an S3M */
    p16(&o, 2);                                           /* unsigned samples */
    put(&o, "SCRM", 4);
    p8(&o, head ? head[48] : vol64(m->gvl));
    p8(&o, m->spd); p8(&o, m->bpm);
    p8(&o, head ? head[51] : (mono ? 0 : 0x80) | (mix < 0 ? 48 : mix < 16 ? 16 : mix > 127 ? 127 : mix));   /* stereo bit, mix volume */
    p8(&o, head ? head[52] : 16);
    int no_pans = keep_chn && orig[53] != 0xfc;           /* it had no pan table: ST3's default L/R positions */
    p8(&o, no_pans ? orig[53] : 0xfc);                    /* 0xfc: a pan table follows */
    for (int i = 0; i < 8; i++) p8(&o, 0);
    p16(&o, 0);
    if (keep_chn) put(&o, orig + 64, 32);                 /* channel settings as they were */
    else for (int c = 0, nl = 0, nr = 0; c < 32; c++)     /* each channel its own L1-8 / R1-8 */
        p8(&o, c >= nch ? 0xff : m->xxc[c].pan < 0x80 ? (nl++ & 7) : 8 + (nr++ & 7));
    put(&o, ord, len);
    size_t pp_ins = o.n; for (int i = 0; i < nins; i++) p16(&o, 0);
    size_t pp_pat = o.n; for (int i = 0; i < npat; i++) p16(&o, 0);
    if (no_pans) ;
    else if (keep_chn) put(&o, orig + o_tab + 2 * (o_ins + o_pat), 32);
    else for (int c = 0; c < 32; c++) p8(&o, c < nch ? 0x20 | (m->xxc[c].pan >> 4) : 0);

    /* instrument headers; sample pointers are patched once the data is placed */
    size_t ins_at[99]; const struct xmp_sample *smp[99]; const struct xmp_subinstrument *sub[99];
    for (int i = 0; i < nins; i++) {
        const struct xmp_instrument *xi = &m->xxi[i];
        int k = xi->nsm > 0 && xi->map[60].ins < xi->nsm ? xi->map[60].ins : 0;
        sub[i] = xi->nsm > 0 ? &xi->sub[k] : NULL;
        smp[i] = sub[i] && sub[i]->sid < m->smp ? &m->xxs[sub[i]->sid] : NULL;
        if (smp[i] && !smp[i]->data) smp[i] = NULL;
        if (xi->nsm > 1) why |= L_MULTI;
        if ((xi->aei.flg | xi->pei.flg | xi->fei.flg) & XMP_ENVELOPE_ON) why |= L_ENV;
        const struct xmp_sample *s = smp[i];
        int ls = 0, le = 0, loop = s && smp_loop(s, &ls, &le);
        if (loop && s->flg & XMP_SAMPLE_LOOP_BIDIR) why |= L_BIDI;
        align16(&o);
        set16(&o, pp_ins + 2 * i, (int)(o.n >> 4));
        ins_at[i] = o.n;
        size_t src_at = head && i < o_ins ? (size_t)rd16(orig + o_tab + 2 * i) * 16 : 0;
        if (src_at && src_at + 80 <= on && same_ins(m, rm, i) && rd32(orig + src_at + 16) == (unsigned long)(s ? s->len : 0)) {   /* untouched: the original header (exact C4 speed) */
            put(&o, orig + src_at, 80);
            if (!o.bad) { o.b[ins_at[i] + 13] = o.b[ins_at[i] + 14] = o.b[ins_at[i] + 15] = 0; o.b[ins_at[i] + 30] = 0; }
            continue;
        }
        p8(&o, 1); pstr(&o, "", 12); p8(&o, 0); p16(&o, 0);
        p32(&o, s ? s->len : 0); p32(&o, ls); p32(&o, le);
        p8(&o, sub[i] ? vol64(sub[i]->vol) : 0); p8(&o, 0); p8(&o, 0);
        p8(&o, (loop ? 1 : 0) | (s && s->flg & XMP_SAMPLE_STEREO ? 2 : 0) | (s && s->flg & XMP_SAMPLE_16BIT ? 4 : 0));
        p32(&o, sub[i] ? c2spd_of(sub[i]->xpo * 128 + sub[i]->fin, 65535) : 8363);
        for (int k2 = 0; k2 < 12; k2++) p8(&o, 0);
        pstr(&o, xi->name, 28); put(&o, "SCRS", 4);
    }

    /* patterns: 64 rows, packed; a shorter pattern gets a C00 on its last row */
    cell_t row[32];
    for (int p = 0; p < npat; p++) {
        const struct xmp_pattern *xp = p < m->pat ? m->xxp[p] : NULL;
        int rows = !xp ? 0 : xp->rows > 64 ? 64 : xp->rows;
        if (xp && xp->rows > 64) why |= L_ROWS;
        align16(&o);
        if (o.n >> 4 > 0xffff) toobig = 1;                /* parapointers are 16-bit paragraphs: 1 MB */
        set16(&o, pp_pat + 2 * p, (int)(o.n >> 4));
        size_t start = o.n; p16(&o, 0);
        for (int r = 0; r < 64; r++) {
            int brk = 0;
            for (int c = 0; c < nch; c++) {
                cell_t *k = &row[c];
                k->note = 255; k->ins = 0; k->vol = 255; k->L = 0; k->raw = NULL;
                if (r >= rows) continue;
                const struct xmp_event *e = &m->xxt[xp->index[c]]->event[r];
                if (raw && p < o_pat && same_ev(e, ref_ev(rm, p, r, c))) {   /* unchanged: the original bytes */
                    k->raw = &raw[((size_t)p * 64 + r) * 32 + c];
                    if (k->raw->f & 0x80 && (k->raw->fx == 2 || k->raw->fx == 3)) brk = 1;
                    continue;
                }
                if (e->note == XMP_KEY_OFF || e->note == XMP_KEY_CUT || e->note == XMP_KEY_FADE) k->note = 254;
                else if (e->note >= 13 && e->note <= 132) k->note = ((e->note - 13) / 12) << 4 | (e->note - 13) % 12;
                else if (e->note) why |= L_NOTES;
                if (e->ins && e->ins <= nins) k->ins = e->ins; else if (e->ins) why |= L_INS;
                if (e->vol) k->vol = e->vol - 1 > 64 ? 64 : e->vol - 1;
                if (e->fxt == 0x0c) {                         /* XM set volume: S3M keeps it in the volume column */
                    if (k->vol == 255) k->vol = e->fxp > 64 ? 64 : e->fxp; else why |= L_FX;
                } else if ((e->fxt || e->fxp) && !s3m_fx(e->fxt, e->fxp, xm, &k->L, &k->q)) why |= L_FX;
                if (!e->vol && (e->f2t || e->f2p)) {          /* volume-column command: into a free effect column */
                    int L, q;
                    if (!k->L && s3m_fx(e->f2t, e->f2p, xm, &L, &q)) { k->L = L; k->q = q; } else why |= L_VOLCMD;
                }
                if (k->L == 'B' || k->L == 'C') brk = 1;
            }
            if (r == rows - 1 && rows < 64 && !brk) {
                int c = 0;
                while (c < nch && (row[c].L || row[c].raw)) c++;
                if (c < nch) { row[c].L = 'C'; row[c].q = 0; } else why |= L_LEN;
            }
            for (int c = 0; c < nch; c++) {
                cell_t *k = &row[c];
                if (k->raw) {
                    if (!k->raw->f) continue;
                    p8(&o, c | k->raw->f);
                    if (k->raw->f & 0x20) { p8(&o, k->raw->note); p8(&o, k->raw->ins); }
                    if (k->raw->f & 0x40) p8(&o, k->raw->vol);
                    if (k->raw->f & 0x80) { p8(&o, k->raw->fx); p8(&o, k->raw->prm); }
                    continue;
                }
                int ni = k->note != 255 || k->ins, flag = c | (ni ? 0x20 : 0) | (k->vol != 255 ? 0x40 : 0) | (k->L ? 0x80 : 0);
                if (!(flag & 0xe0)) continue;
                p8(&o, flag);
                if (ni) { p8(&o, k->note); p8(&o, k->ins); }
                if (k->vol != 255) p8(&o, k->vol);
                if (k->L) { p8(&o, k->L - 'A' + 1); p8(&o, k->q); }
            }
            p8(&o, 0);
        }
        set16(&o, start, (int)(o.n - start));
    }

    /* sample data: unsigned, stereo as left then right */
    for (int i = 0; i < nins; i++) {
        const struct xmp_sample *s = smp[i];
        if (!s || s->len <= 0) continue;
        align16(&o);
        size_t seg = o.n >> 4;
        if (!o.bad) { o.b[ins_at[i] + 13] = (unsigned char)(seg >> 16); o.b[ins_at[i] + 14] = (unsigned char)seg; o.b[ins_at[i] + 15] = (unsigned char)(seg >> 8); }
        int st = s->flg & XMP_SAMPLE_STEREO ? 2 : 1;
        for (int ch = 0; ch < st; ch++)
            for (int j = 0; j < s->len; j++) {
                if (s->flg & XMP_SAMPLE_16BIT) p16(&o, ((const short *)s->data)[j * st + ch] + 32768);
                else p8(&o, ((const signed char *)s->data)[j * st + ch] + 128);
            }
    }

    free(raw); ref_close(&ref);
    lost_list(lost, lostn, why, lost_name, 10);
    if (toobig) { if (lost && lostn) snprintf(lost, lostn, "too big for S3M"); free(o.b); return -1; }
    return out_write(&o, path);
}
