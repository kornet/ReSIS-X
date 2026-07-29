/*
 * sis.h - public API for KTF/Brew .sis (SAF/SIS) image containers
 *
 * These files store 8-bit indexed frames. Compression is a weird split of
 * zlib/deflate: chunk 11 holds the dynamic Huffman tables, chunk 4 holds
 * the payload (after a fake zlib header). We stitch them back into a raw
 * deflate stream and hand it to zlib.
 */
#ifndef SIS_H
#define SIS_H

#include <wchar.h>

#define SIS_MAX_FRAMES 128

typedef struct SisFrame {
    int width;
    int height;
    int bpp;
    int method;
    unsigned char *pixels; /* indexed 8-bit, width * height, owned by SisImage */
} SisFrame;

typedef struct SisImage {
    int frame_count;
    SisFrame frames[SIS_MAX_FRAMES];
    unsigned char palette[768]; /* RGB triplets */
    int transparent_index;      /* -1 if the file has no chunk 6 */
} SisImage;

/* Load and decode a .sis file. errbuf is optional (may be NULL); ASCII message. */
int sis_load(const wchar_t *path, SisImage *out, char *errbuf, int errbuf_len);

/* Release pixel buffers. Safe to call on a zeroed or partially filled image. */
void sis_free(SisImage *img);

/*
 * Write a GIF89a. If frame_index is -1, every frame is written (looping
 * animation). Otherwise only that one frame is exported.
 * Returns 0 on success.
 */
int sis_save_gif(const wchar_t *path, const SisImage *img, int frame_index);

#endif /* SIS_H */
