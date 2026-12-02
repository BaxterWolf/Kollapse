/* modsave.h - write a loaded libxmp module as .MOD */
#ifndef MODSAVE_H
#define MODSAVE_H
#include <stddef.h>
struct xmp_module;
/* lost: what didn't fit ("" if nothing). 0 ok, -1 error */
/* src: 1 from libxmp's XM loader, 2 from its S3M/IT loader, 0 anything else (see s3msave.h) */
/* orig: the original file when the song was a MOD (unchanged parts are written back from it), else NULL */
int mod_save(const struct xmp_module *m, const char *path, const unsigned char *orig, size_t on, int src, char *lost, size_t lostn);
#endif
