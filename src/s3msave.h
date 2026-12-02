/* s3msave.h - write a loaded libxmp module as .S3M */
#ifndef S3MSAVE_H
#define S3MSAVE_H
#include <stddef.h>
struct xmp_module;
/* orig: the original file when the song was an S3M (flags, volumes and every unchanged part are written
   back from it), else NULL.
   lost: what didn't fit, comma separated ("" if nothing). 0 ok, -1 error */
/* src: where m came from - 1 libxmp's XM loader (blank last pattern), 2 its S3M/IT loader (S3M-style effect
   codes), 0 anything else (MOD-style codes) */
/* mix, mono: the source's mix volume (-1: default) and mono setting, used when converting from IT */
int s3m_save(const struct xmp_module *m, const char *path, const unsigned char *orig, size_t on, int src, int mix, int mono,
             char *lost, size_t lostn);
#endif
