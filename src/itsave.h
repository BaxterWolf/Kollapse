/* itsave.h - write a loaded libxmp module as .IT */
#ifndef ITSAVE_H
#define ITSAVE_H
#include <stddef.h>
struct xmp_module;
/* orig: the original file when the song was an IT (flags, volumes and every unchanged part are written
   back from it), else NULL.
   msg: song message or NULL. lost: what didn't fit ("" if nothing). 0 ok, -1 error */
/* src: 1 from libxmp's XM loader, 2 from its S3M/IT loader, 0 anything else (see s3msave.h) */
/* mix, mono: the source's mix volume (-1: default 48) and mono setting, used when converting from S3M */
int it_save(const struct xmp_module *m, const char *path, const unsigned char *orig, size_t on, int src, int linear,
            int mix, int mono, const char *msg, char *lost, size_t lostn);
#endif
