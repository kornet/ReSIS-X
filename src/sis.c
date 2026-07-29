/*
 * sis.c - decode .sis containers, resolve palettes, write GIF89a
 */
#include "sis.h"
#include "sis_private.h"
#include "sis_plat.h"
#include "master_palette.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <zlib.h>

/* -------------------------------------------------------------------------- */
/* Bit I/O                                                                    */
/* -------------------------------------------------------------------------- */

unsigned int bit_reader_read(BitReader *r, int n)
{
    unsigned int val;

    if (n == 0)
        return 0;

    while (r->bit_count < n) {
        unsigned int b = 0;
        if (r->byte_offset < r->size)
            b = r->data[r->byte_offset++];
        r->bit_buffer |= b << r->bit_count;
        r->bit_count += 8;
    }

    val = r->bit_buffer & ((1u << n) - 1u);
    r->bit_buffer >>= n;
    r->bit_count -= n;
    return val;
}

void bit_writer_init(BitWriter *w)
{
    memset(w, 0, sizeof(*w));
}

void bit_writer_free(BitWriter *w)
{
    free(w->data);
    w->data = NULL;
    w->size = w->capacity = 0;
}

static int bit_writer_grow(BitWriter *w)
{
    int cap = w->capacity ? w->capacity * 2 : 1024;
    unsigned char *p = realloc(w->data, (size_t)cap);
    if (!p)
        return -1;
    w->data = p;
    w->capacity = cap;
    return 0;
}

void bit_writer_bits(BitWriter *w, int code, int size)
{
    w->bit_buf |= (unsigned int)code << w->bit_cnt;
    w->bit_cnt += size;
    while (w->bit_cnt >= 8) {
        if (w->size >= w->capacity && bit_writer_grow(w) != 0)
            return;
        w->data[w->size++] = (unsigned char)(w->bit_buf & 0xFF);
        w->bit_buf >>= 8;
        w->bit_cnt -= 8;
    }
}

void bit_writer_flush(BitWriter *w)
{
    if (w->bit_cnt <= 0)
        return;
    if (w->size >= w->capacity && bit_writer_grow(w) != 0)
        return;
    w->data[w->size++] = (unsigned char)(w->bit_buf & 0xFF);
    w->bit_buf = 0;
    w->bit_cnt = 0;
}

/* -------------------------------------------------------------------------- */
/* Huffman                                                                    */
/* -------------------------------------------------------------------------- */

void huffman_build(HuffmanTree *tree, const int *code_lengths, int num_symbols)
{
    int max_len = 0;
    int bl_count[16] = {0};
    int next_code[16] = {0};
    int min_len = 0;
    int code = 0;
    int i, l, symbol;

    tree->count = 0;

    for (i = 0; i < num_symbols; i++) {
        if (code_lengths[i] > max_len)
            max_len = code_lengths[i];
    }
    if (max_len == 0)
        return;

    for (i = 0; i < num_symbols; i++) {
        if (code_lengths[i] > 0)
            bl_count[code_lengths[i]]++;
    }

    for (l = 1; l <= max_len; l++) {
        if (bl_count[l] > 0) {
            min_len = l;
            break;
        }
    }

    /* Pad the longest length so the tree is complete — matches what brew.dll did. */
    if (min_len > 0) {
        int y = 1 << min_len;
        for (l = min_len; l < max_len; l++) {
            y -= bl_count[l];
            y <<= 1;
        }
        y -= bl_count[max_len];
        if (y >= 0)
            bl_count[max_len] += y;
    }

    for (i = 1; i <= max_len; i++) {
        code = (code + bl_count[i - 1]) << 1;
        next_code[i] = code;
    }

    for (symbol = 0; symbol < num_symbols; symbol++) {
        int len = code_lengths[symbol];
        if (len > 0) {
            tree->entries[tree->count].symbol = symbol;
            tree->entries[tree->count].length = len;
            tree->entries[tree->count].code = (unsigned int)next_code[len];
            tree->count++;
            next_code[len]++;
        }
    }
}

int huffman_decode(const HuffmanTree *tree, BitReader *r)
{
    unsigned int code = 0;
    int len, i;

    for (len = 1; len <= 15; len++) {
        if (r->bit_count == 0 && r->byte_offset >= r->size)
            return -1;
        code = (code << 1) | bit_reader_read(r, 1);
        for (i = 0; i < tree->count; i++) {
            if (tree->entries[i].length == len && tree->entries[i].code == code)
                return tree->entries[i].symbol;
        }
    }
    return -1;
}

/* Walk chunk 11 just far enough to learn where the Huffman header ends. */
int chunk11_bits_used(const unsigned char *data, int len)
{
    static const int cl_order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };
    BitReader r;
    HuffmanTree cl_tree;
    int cl_lengths[19] = {0};
    int *lengths;
    int lengths_count = 0;
    int hlit, hdist, hclen, i;
    unsigned int t;

    bit_reader_init(&r, data, len);

    t = bit_reader_read(&r, 14);
    hlit  = (int)(t & 0x1f) + 257;
    hdist = (int)((t >> 5) & 0x1f) + 1;
    hclen = (int)((t >> 10) & 0xf) + 4;

    for (i = 0; i < hclen; i++)
        cl_lengths[cl_order[i]] = (int)bit_reader_read(&r, 3);

    huffman_build(&cl_tree, cl_lengths, 19);

    lengths = malloc((size_t)(hlit + hdist + 100) * sizeof(int));
    if (!lengths)
        return -1;

    while (lengths_count < hlit + hdist) {
        int sym = huffman_decode(&cl_tree, &r);
        int extra, rep, last, j;

        if (sym < 0) {
            free(lengths);
            return -1;
        }

        if (sym < 16) {
            lengths[lengths_count++] = sym;
        } else if (sym == 16) {
            extra = (int)bit_reader_read(&r, 2);
            rep = extra + 3;
            last = lengths_count > 0 ? lengths[lengths_count - 1] : 0;
            for (j = 0; j < rep; j++)
                lengths[lengths_count++] = last;
        } else if (sym == 17) {
            extra = (int)bit_reader_read(&r, 3);
            rep = extra + 3;
            for (j = 0; j < rep; j++)
                lengths[lengths_count++] = 0;
        } else { /* 18 */
            extra = (int)bit_reader_read(&r, 7);
            rep = extra + 11;
            for (j = 0; j < rep; j++)
                lengths[lengths_count++] = 0;
        }
    }

    free(lengths);
    return r.byte_offset * 8 - r.bit_count;
}

/* -------------------------------------------------------------------------- */
/* Inflate: stitch chunk 11 + chunk 4 into a raw DEFLATE block                */
/* -------------------------------------------------------------------------- */

unsigned char *sis_inflate_frame(const unsigned char *chunk4, int chunk4_len,
                                 const unsigned char *chunk11, int chunk11_len,
                                 int bits_in_chunk11, int expected_len)
{
    BitWriter stream;
    BitReader r11, r4;
    unsigned char *out;
    z_stream strm;
    int i, ret, payload_bits;

    bit_writer_init(&stream);

    /* BFINAL=1, BTYPE=2 (dynamic Huffman) → 0b101 = 5, written LSB-first */
    bit_writer_bits(&stream, 5, 3);

    bit_reader_init(&r11, chunk11, chunk11_len);
    for (i = 0; i < bits_in_chunk11; i++)
        bit_writer_bits(&stream, (int)bit_reader_read(&r11, 1), 1);

    bit_reader_init(&r4, chunk4, chunk4_len);
    /* Skip 16-bit zlib CMF/FLG + the original 3-bit block header. */
    bit_reader_read(&r4, 19);

    payload_bits = chunk4_len * 8 - 19;
    for (i = 0; i < payload_bits; i++)
        bit_writer_bits(&stream, (int)bit_reader_read(&r4, 1), 1);

    bit_writer_flush(&stream);

    out = malloc((size_t)expected_len);
    if (!out) {
        bit_writer_free(&stream);
        return NULL;
    }

    memset(&strm, 0, sizeof(strm));
    strm.next_in = stream.data;
    strm.avail_in = (uInt)stream.size;
    strm.next_out = out;
    strm.avail_out = (uInt)expected_len;

    ret = inflateInit2(&strm, -15); /* raw deflate, no zlib/gzip wrapper */
    if (ret != Z_OK) {
        free(out);
        bit_writer_free(&stream);
        return NULL;
    }

    ret = inflate(&strm, Z_FINISH);
    inflateEnd(&strm);
    bit_writer_free(&stream);

    if (ret == Z_STREAM_END || strm.avail_out == 0)
        return out;

    free(out);
    return NULL;
}

/* -------------------------------------------------------------------------- */
/* Palette                                                                    */
/* -------------------------------------------------------------------------- */

static int load_bmp_palette(const wchar_t *path, int want_w, int want_h,
                            unsigned char *out_rgb)
{
    FILE *f;
    unsigned char header[54];
    unsigned char bmp_pal[1024];
    int bpp, bmp_w, bmp_h, i;

    f = sis_wfopen(path, L"rb");
    if (!f)
        return 0;

    if (fread(header, 1, 54, f) != 54) {
        fclose(f);
        return 0;
    }

    bpp   = header[28] | (header[29] << 8);
    bmp_w = header[18] | (header[19] << 8) | (header[20] << 16) | (header[21] << 24);
    bmp_h = header[22] | (header[23] << 8) | (header[24] << 16) | (header[25] << 24);
    /* BMP height can be negative (top-down); compare absolute size. */
    if (bmp_h < 0)
        bmp_h = -bmp_h;

    if (bpp != 8 || bmp_w != want_w || bmp_h != want_h) {
        fclose(f);
        return 0;
    }

    if (fread(bmp_pal, 1, 1024, f) != 1024) {
        fclose(f);
        return 0;
    }
    fclose(f);

    /* BMP stores BGRA; we want RGB. */
    for (i = 0; i < 256; i++) {
        out_rgb[i * 3]     = bmp_pal[i * 4 + 2];
        out_rgb[i * 3 + 1] = bmp_pal[i * 4 + 1];
        out_rgb[i * 3 + 2] = bmp_pal[i * 4];
    }
    return 1;
}

typedef struct {
    int w, h;
    unsigned char *out_rgb;
    int found;
} PaletteScan;

static int palette_bmp_cb(const wchar_t *full_path, const wchar_t *name,
                          int is_dir, void *userdata)
{
    PaletteScan *scan = userdata;
    const wchar_t *ext;

    (void)full_path;
    if (is_dir)
        return 0;

    ext = wcsrchr(name, L'.');
    if (!ext || sis_wcsicmp(ext, L".bmp") != 0)
        return 0;

    if (load_bmp_palette(full_path, scan->w, scan->h, scan->out_rgb)) {
        scan->found = 1;
        return 1;
    }
    return 0;
}

void sis_resolve_palette(const wchar_t *sis_path, int w, int h, unsigned char *out_rgb)
{
    wchar_t dir[SIS_PATH_MAX];
    wchar_t stem[SIS_PATH_MAX];
    wchar_t bmp_path[SIS_PATH_MAX];
    wchar_t *slash;
    wchar_t *ext;
    PaletteScan scan;
    int i;

    wcsncpy(dir, sis_path, SIS_PATH_MAX - 1);
    dir[SIS_PATH_MAX - 1] = L'\0';
    slash = wcsrchr(dir, L'\\');
    if (!slash)
        slash = wcsrchr(dir, L'/');
    if (slash)
        *slash = L'\0';
    else
        wcscpy(dir, L".");

    wcsncpy(stem, sis_path, SIS_PATH_MAX - 1);
    stem[SIS_PATH_MAX - 1] = L'\0';
    ext = wcsrchr(stem, L'.');
    if (ext)
        *ext = L'\0';

    /* Prefer foo.bmp next to foo.sis */
    sis_snwprintf(bmp_path, SIS_PATH_MAX, L"%s.bmp", stem);
    bmp_path[SIS_PATH_MAX - 1] = L'\0';
    if (load_bmp_palette(bmp_path, w, h, out_rgb))
        return;

    /* Otherwise any 8-bit BMP in the same folder with matching dimensions. */
    scan.w = w;
    scan.h = h;
    scan.out_rgb = out_rgb;
    scan.found = 0;
    sis_dir_foreach(dir, palette_bmp_cb, &scan);
    if (scan.found)
        return;

    /* Last resort: hard-coded master palette (also BGRA). */
    for (i = 0; i < 256; i++) {
        out_rgb[i * 3]     = MASTER_PALETTE[i * 4 + 2];
        out_rgb[i * 3 + 1] = MASTER_PALETTE[i * 4 + 1];
        out_rgb[i * 3 + 2] = MASTER_PALETTE[i * 4];
    }
}

/* -------------------------------------------------------------------------- */
/* GIF writer                                                                 */
/* -------------------------------------------------------------------------- */

static void write_u16_le(FILE *f, int v)
{
    unsigned char b[2];
    b[0] = (unsigned char)(v & 0xFF);
    b[1] = (unsigned char)((v >> 8) & 0xFF);
    fwrite(b, 1, 2, f);
}

static void write_gif_image(FILE *f, const SisFrame *frame, const unsigned char *pixels,
                            int delay_cs, int transparent_index)
{
    BitWriter lzw;
    int total = frame->width * frame->height;
    int i, pos;

    /* Graphic Control Extension */
    if (transparent_index >= 0 && transparent_index < 256) {
        unsigned char gce[8] = {0x21, 0xF9, 4, 0x01, 0, 0, 0, 0};
        gce[4] = (unsigned char)(delay_cs & 0xFF);
        gce[5] = (unsigned char)((delay_cs >> 8) & 0xFF);
        gce[6] = (unsigned char)transparent_index;
        fwrite(gce, 1, 8, f);
    } else if (delay_cs > 0) {
        unsigned char gce[8] = {0x21, 0xF9, 4, 0x00, 0, 0, 0, 0};
        gce[4] = (unsigned char)(delay_cs & 0xFF);
        gce[5] = (unsigned char)((delay_cs >> 8) & 0xFF);
        fwrite(gce, 1, 8, f);
    }

    fputc(0x2C, f); /* Image Descriptor */
    write_u16_le(f, 0);
    write_u16_le(f, 0);
    write_u16_le(f, frame->width);
    write_u16_le(f, frame->height);
    fputc(0, f);    /* no local color table */
    fputc(8, f);    /* LZW minimum code size */

    /*
     * Uncompressed LZW: emit clear codes often enough that the code width
     * never grows past 9 bits. Clear=256, EOI=257.
     */
    bit_writer_init(&lzw);
    bit_writer_bits(&lzw, 256, 9);
    for (i = 0; i < total; i++) {
        bit_writer_bits(&lzw, pixels[i], 9);
        if ((i + 1) % 250 == 0)
            bit_writer_bits(&lzw, 256, 9);
    }
    bit_writer_bits(&lzw, 257, 9);
    bit_writer_flush(&lzw);

    pos = 0;
    while (pos < lzw.size) {
        int block = lzw.size - pos;
        if (block > 255)
            block = 255;
        fputc(block, f);
        fwrite(lzw.data + pos, 1, (size_t)block, f);
        pos += block;
    }
    fputc(0, f);
    bit_writer_free(&lzw);
}

int sis_save_gif(const wchar_t *path, const SisImage *img, int frame_index)
{
    FILE *f;
    int first, last, i;
    int multi;
    int delay;

    if (!img || img->frame_count <= 0)
        return -1;

    if (frame_index >= 0) {
        if (frame_index >= img->frame_count)
            return -1;
        first = last = frame_index;
    } else {
        first = 0;
        last = img->frame_count - 1;
    }

    multi = (last > first);
    delay = multi ? 10 : 0; /* 100 ms between animation frames */

    f = sis_wfopen(path, L"wb");
    if (!f)
        return -1;

    fwrite("GIF89a", 1, 6, f);
    write_u16_le(f, img->frames[first].width);
    write_u16_le(f, img->frames[first].height);
    fputc(0x80 | 0x07, f); /* GCT present, 256 entries */
    fputc(0, f);           /* background */
    fputc(0, f);           /* aspect */
    fwrite(img->palette, 1, 768, f);

    if (multi) {
        /* Netscape loop extension — loop forever */
        unsigned char ns[19] = {
            0x21, 0xFF, 11,
            'N','E','T','S','C','A','P','E','2','.','0',
            3, 1, 0, 0, 0
        };
        fwrite(ns, 1, 19, f);
    }

    for (i = first; i <= last; i++)
        write_gif_image(f, &img->frames[i], img->frames[i].pixels,
                        delay, img->transparent_index);

    fputc(0x3B, f);
    fclose(f);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Container parse + decode                                                   */
/* -------------------------------------------------------------------------- */

static void set_err(char *errbuf, int errbuf_len, const char *msg)
{
    if (errbuf && errbuf_len > 0) {
        strncpy(errbuf, msg, (size_t)errbuf_len - 1);
        errbuf[errbuf_len - 1] = '\0';
    }
}

void sis_free(SisImage *img)
{
    int i;
    if (!img)
        return;
    for (i = 0; i < img->frame_count; i++) {
        free(img->frames[i].pixels);
        img->frames[i].pixels = NULL;
    }
    img->frame_count = 0;
}

int sis_load(const wchar_t *path, SisImage *out, char *errbuf, int errbuf_len)
{
    FILE *f;
    unsigned char *raw = NULL;
    long size;
    int header_size, off;
    const unsigned char *chunk11 = NULL;
    int chunk11_len = 0;
    int bits11;
    int i;

    memset(out, 0, sizeof(*out));
    out->transparent_index = -1;

    f = sis_wfopen(path, L"rb");
    if (!f) {
        set_err(errbuf, errbuf_len, "cannot open file");
        return -1;
    }

    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0) {
        fclose(f);
        set_err(errbuf, errbuf_len, "cannot read file size");
        return -1;
    }
    fseek(f, 0, SEEK_SET);

    raw = malloc((size_t)size);
    if (!raw) {
        fclose(f);
        set_err(errbuf, errbuf_len, "out of memory");
        return -1;
    }
    if (fread(raw, 1, (size_t)size, f) != (size_t)size) {
        free(raw);
        fclose(f);
        set_err(errbuf, errbuf_len, "short read");
        return -1;
    }
    fclose(f);

    if (size < 12 ||
        (memcmp(raw, "SAF\0", 4) != 0 && memcmp(raw, "SIS\0", 4) != 0)) {
        free(raw);
        set_err(errbuf, errbuf_len, "not a SAF/SIS file");
        return -1;
    }

    /*
     * Chunk layout: type(1) + length(2 BE) + payload.
     * Type 4 is odd — after the descriptor comes another length(2 BE)
     * and then the compressed bytes. We keep those pointers in side
     * arrays until inflate is done (raw still owns the memory).
     */
    {
        int n = 0;
        const unsigned char *comp_ptr[SIS_MAX_FRAMES];
        int comp_len[SIS_MAX_FRAMES];

        header_size = (raw[10] << 8) | raw[11];
        off = 12 + header_size;

        while (off + 3 <= size) {
            int type = raw[off];
            int len;

            if (type == 0xFF)
                break;
            len = (raw[off + 1] << 8) | raw[off + 2];
            if (off + 3 + len > size)
                break;

            if (type == 11) {
                chunk11 = raw + off + 3;
                chunk11_len = len;
            } else if (type == 6 && len >= 1) {
                out->transparent_index = raw[off + 3];
            } else if (type == 4) {
                const unsigned char *desc = raw + off + 3;
                int comp_start, clen;

                if (n >= SIS_MAX_FRAMES) {
                    off += 3 + len;
                    if (off + 2 <= size) {
                        clen = (raw[off] << 8) | raw[off + 1];
                        off += 2 + clen;
                    }
                    continue;
                }

                out->frames[n].width  = (len >= 5) ? desc[1] : 0;
                out->frames[n].height = (len >= 5) ? desc[2] : 0;
                out->frames[n].bpp    = (len >= 5) ? desc[3] : 0;
                out->frames[n].method = (len >= 5) ? desc[4] : 0;
                out->frames[n].pixels = NULL;

                comp_start = off + 3 + len;
                if (comp_start + 2 > size)
                    break;
                clen = (raw[comp_start] << 8) | raw[comp_start + 1];
                if (comp_start + 2 + clen > size)
                    break;

                comp_ptr[n] = raw + comp_start + 2;
                comp_len[n] = clen;
                n++;
                off = comp_start + 2 + clen;
                continue;
            }

            off += 3 + len;
        }

        out->frame_count = n;

        if (n == 0) {
            free(raw);
            set_err(errbuf, errbuf_len, "no image chunks (type 4)");
            return -1;
        }
        if (!chunk11) {
            free(raw);
            set_err(errbuf, errbuf_len, "missing Huffman chunk (type 11)");
            return -1;
        }

        bits11 = chunk11_bits_used(chunk11, chunk11_len);
        if (bits11 < 0) {
            free(raw);
            set_err(errbuf, errbuf_len, "bad dynamic Huffman header");
            return -1;
        }

        for (i = 0; i < n; i++) {
            int expect = out->frames[i].width * out->frames[i].height;
            out->frames[i].pixels = sis_inflate_frame(
                comp_ptr[i], comp_len[i],
                chunk11, chunk11_len,
                bits11, expect);
            if (!out->frames[i].pixels) {
                sis_free(out);
                free(raw);
                set_err(errbuf, errbuf_len, "inflate failed");
                return -1;
            }
        }

        sis_resolve_palette(path, out->frames[0].width, out->frames[0].height,
                            out->palette);
    }

    free(raw);
    return 0;
}
