/*
 * Internals shared by the sis decoder modules.
 * Not part of the public API — include from .c files only.
 */
#ifndef SIS_PRIVATE_H
#define SIS_PRIVATE_H

#include <stddef.h>
#include <wchar.h>

/* ---- bit reader (LSB-first, same as DEFLATE) ---- */

typedef struct BitReader {
    const unsigned char *data;
    int size;
    int byte_offset;
    unsigned int bit_buffer;
    int bit_count;
} BitReader;

static inline void bit_reader_init(BitReader *r, const unsigned char *data, int size)
{
    r->data = data;
    r->size = size;
    r->byte_offset = 0;
    r->bit_buffer = 0;
    r->bit_count = 0;
}

unsigned int bit_reader_read(BitReader *r, int n);

/* ---- growing bit/byte buffer (used for stream rebuild + GIF LZW) ---- */

typedef struct BitWriter {
    unsigned char *data;
    int size;
    int capacity;
    unsigned int bit_buf;
    int bit_cnt;
} BitWriter;

void bit_writer_init(BitWriter *w);
void bit_writer_free(BitWriter *w);
void bit_writer_bits(BitWriter *w, int code, int size);
void bit_writer_flush(BitWriter *w);

/* ---- canonical Huffman (only needed while measuring chunk 11) ---- */

typedef struct HuffmanEntry {
    int symbol;
    int length;
    unsigned int code;
} HuffmanEntry;

typedef struct HuffmanTree {
    HuffmanEntry entries[320];
    int count;
} HuffmanTree;

void huffman_build(HuffmanTree *tree, const int *code_lengths, int num_symbols);
int huffman_decode(const HuffmanTree *tree, BitReader *r);

/* How many bits of chunk 11 make up the dynamic Huffman header. */
int chunk11_bits_used(const unsigned char *data, int len);

/*
 * Rebuild a raw DEFLATE block from chunk 11 + chunk 4 and inflate it.
 * Caller frees the returned buffer. expected_len is width * height.
 */
unsigned char *sis_inflate_frame(const unsigned char *chunk4, int chunk4_len,
                                 const unsigned char *chunk11, int chunk11_len,
                                 int bits_in_chunk11, int expected_len);

/* Pick an RGB palette: same-named BMP, then any matching BMP nearby, then master. */
void sis_resolve_palette(const wchar_t *sis_path, int w, int h, unsigned char *out_rgb);

#endif /* SIS_PRIVATE_H */
