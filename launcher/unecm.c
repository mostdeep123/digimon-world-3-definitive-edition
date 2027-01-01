#include "unecm.h"
#include "compat.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define unecm_seek(f, o, w) _fseeki64((f), (o), (w))
#define unecm_tell(f) ((long long)_ftelli64((f)))
#else
#define unecm_seek(f, o, w) fseeko((f), (off_t)(o), (w))
#define unecm_tell(f) ((long long)ftello((f)))
#endif

static uint8_t ecc_f_lut[256];
static uint8_t ecc_b_lut[256];
static uint32_t edc_lut[256];
static int luts_ready;

static void eccedc_init(void) {
    uint32_t i, j, edc;
    if (luts_ready) return;
    for (i = 0; i < 256; i++) {
        j = (i << 1) ^ (i & 0x80 ? 0x11D : 0);
        ecc_f_lut[i] = (uint8_t)j;
        ecc_b_lut[i ^ j] = (uint8_t)i;
        edc = i;
        for (j = 0; j < 8; j++) {
            edc = (edc >> 1) ^ (edc & 1 ? 0xD8018001u : 0);
        }
        edc_lut[i] = edc;
    }
    luts_ready = 1;
}

static uint32_t edc_compute(uint32_t edc, const uint8_t *src, size_t size) {
    while (size--) {
        edc = (edc >> 8) ^ edc_lut[(edc ^ *src++) & 0xFF];
    }
    return edc;
}

static void put_le32(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFF);
    dst[1] = (uint8_t)((v >> 8) & 0xFF);
    dst[2] = (uint8_t)((v >> 16) & 0xFF);
    dst[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void ecc_compute_block(const uint8_t *src, uint32_t major_count, uint32_t minor_count,
                              uint32_t major_mult, uint32_t minor_inc, uint8_t *dest) {
    uint32_t size = major_count * minor_count;
    uint32_t major, minor;

    for (major = 0; major < major_count; major++) {
        uint32_t idx = (major >> 1) * major_mult + (major & 1);
        uint8_t ecc_a = 0, ecc_b = 0;
        for (minor = 0; minor < minor_count; minor++) {
            uint8_t temp = src[idx];
            idx += minor_inc;
            if (idx >= size) idx -= size;
            ecc_a ^= temp;
            ecc_b ^= temp;
            ecc_a = ecc_f_lut[ecc_a];
        }
        ecc_a = ecc_b_lut[ecc_f_lut[ecc_a] ^ ecc_b];
        dest[major] = ecc_a;
        dest[major + major_count] = ecc_a ^ ecc_b;
    }
}

static void ecc_generate_sector(uint8_t *sector, int zeroaddress) {
    uint8_t saved[4];
    if (zeroaddress) {
        memcpy(saved, sector + 12, 4);
        memset(sector + 12, 0, 4);
    }
    ecc_compute_block(sector + 12, 86, 24, 2, 86, sector + 2076);
    ecc_compute_block(sector + 12, 52, 43, 86, 88, sector + 2248);
    if (zeroaddress) {
        memcpy(sector + 12, saved, 4);
    }
}

static void reconstruct_sector(uint8_t *sector, int type) {
    static const uint8_t sync[12] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};

    if (type == 1) {
        memcpy(sector, sync, 12);
        sector[15] = 0x01;
        put_le32(sector + 2064, edc_compute(0, sector, 2064));
        memset(sector + 2068, 0, 8);
        ecc_generate_sector(sector, 0);
    } else if (type == 2) {
        memcpy(sector + 16, sector + 20, 4);
        put_le32(sector + 2072, edc_compute(0, sector + 16, 2056));
        ecc_generate_sector(sector, 1);
    } else if (type == 3) {
        memcpy(sector + 16, sector + 20, 4);
        put_le32(sector + 2348, edc_compute(0, sector + 16, 2332));
    }
}

int unecm_is_ecm_file(const char *path) {
    FILE *f;
    uint8_t hdr[4];
    size_t n;

    if (!path || !path[0]) return 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    n = fread(hdr, 1, 4, f);
    fclose(f);
    return n == 4 && hdr[0] == 'E' && hdr[1] == 'C' && hdr[2] == 'M' && hdr[3] == 0;
}

int unecm_decompress(const char *in_path, const char *out_path,
                     UnecmProgressFn progress, void *user,
                     char *err, size_t err_size) {
    FILE *in = NULL, *out = NULL;
    char tmp_path[1500];
    uint8_t hdr[4], sector[2352], *copy_buf = NULL;
    long long in_size = 0;
    uint32_t out_edc = 0;
    int last_pct = -1;
    int tmp_created = 0;
    int ok = 0;

    eccedc_init();
    if (err && err_size) err[0] = '\0';

    in = fopen(in_path, "rb");
    if (!in) {
        if (err && err_size) snprintf(err, err_size, "cannot open %s: %s", in_path, strerror(errno));
        goto done;
    }
    if (unecm_seek(in, 0, SEEK_END) == 0) {
        in_size = unecm_tell(in);
        unecm_seek(in, 0, SEEK_SET);
    }
    if (fread(hdr, 1, 4, in) != 4 || memcmp(hdr, "ECM\0", 4) != 0) {
        if (err && err_size) snprintf(err, err_size, "not an ECM file");
        goto done;
    }

    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
    out = fopen(tmp_path, "wb");
    if (!out) {
        if (err && err_size) snprintf(err, err_size, "cannot create %s: %s", tmp_path, strerror(errno));
        goto done;
    }
    tmp_created = 1;
    copy_buf = (uint8_t *)malloc(65536);
    if (!copy_buf) {
        if (err && err_size) snprintf(err, err_size, "out of memory");
        goto done;
    }

    for (;;) {
        int c = fgetc(in);
        int type, bits;
        uint32_t num;

        if (c == EOF) {
            if (err && err_size) snprintf(err, err_size, "unexpected EOF in ECM stream");
            goto done;
        }
        type = c & 3;
        num = (uint32_t)((c >> 2) & 0x1F);
        bits = 5;
        while (c & 0x80) {
            c = fgetc(in);
            if (c == EOF) {
                if (err && err_size) snprintf(err, err_size, "unexpected EOF in ECM header");
                goto done;
            }
            if (bits >= 32) {
                if (err && err_size) snprintf(err, err_size, "corrupt ECM count");
                goto done;
            }
            num |= (uint32_t)(c & 0x7F) << bits;
            bits += 7;
        }
        if (num == 0xFFFFFFFFu) {
            break;
        }
        num++;

        if (type == 0) {
            while (num > 0) {
                size_t chunk = num > 65536u ? 65536u : (size_t)num;
                if (fread(copy_buf, 1, chunk, in) != chunk) {
                    if (err && err_size) snprintf(err, err_size, "unexpected EOF reading ECM data");
                    goto done;
                }
                if (fwrite(copy_buf, 1, chunk, out) != chunk) {
                    if (err && err_size) snprintf(err, err_size, "write failed: %s", strerror(errno));
                    goto done;
                }
                out_edc = edc_compute(out_edc, copy_buf, chunk);
                num -= (uint32_t)chunk;
            }
        } else {
            while (num-- > 0) {
                if (type == 1) {
                    memset(sector, 0, sizeof(sector));
                    if (fread(sector + 12, 1, 3, in) != 3 || fread(sector + 16, 1, 2048, in) != 2048) {
                        if (err && err_size) snprintf(err, err_size, "unexpected EOF in ECM type 1 sector");
                        goto done;
                    }
                    reconstruct_sector(sector, 1);
                    if (fwrite(sector, 1, 2352, out) != 2352) {
                        if (err && err_size) snprintf(err, err_size, "write failed: %s", strerror(errno));
                        goto done;
                    }
                    out_edc = edc_compute(out_edc, sector, 2352);
                } else if (type == 2) {
                    memset(sector, 0, sizeof(sector));
                    if (fread(sector + 20, 1, 2052, in) != 2052) {
                        if (err && err_size) snprintf(err, err_size, "unexpected EOF in ECM type 2 sector");
                        goto done;
                    }
                    reconstruct_sector(sector, 2);
                    if (fwrite(sector + 16, 1, 2336, out) != 2336) {
                        if (err && err_size) snprintf(err, err_size, "write failed: %s", strerror(errno));
                        goto done;
                    }
                    out_edc = edc_compute(out_edc, sector + 16, 2336);
                } else {
                    memset(sector, 0, sizeof(sector));
                    if (fread(sector + 20, 1, 2328, in) != 2328) {
                        if (err && err_size) snprintf(err, err_size, "unexpected EOF in ECM type 3 sector");
                        goto done;
                    }
                    reconstruct_sector(sector, 3);
                    if (fwrite(sector + 16, 1, 2336, out) != 2336) {
                        if (err && err_size) snprintf(err, err_size, "write failed: %s", strerror(errno));
                        goto done;
                    }
                    out_edc = edc_compute(out_edc, sector + 16, 2336);
                }
            }
        }

        if (progress && in_size > 0) {
            long long pos = unecm_tell(in);
            int pct = pos > 0 ? (int)((pos * 100LL) / in_size) : 0;
            if (pct > 100) pct = 100;
            if (pct != last_pct) {
                last_pct = pct;
                progress(pct, user);
            }
        }
    }

    if (fread(hdr, 1, 4, in) != 4) {
        if (err && err_size) snprintf(err, err_size, "missing ECM checksum");
        goto done;
    }
    {
        uint32_t expected = (uint32_t)hdr[0] | ((uint32_t)hdr[1] << 8) |
                            ((uint32_t)hdr[2] << 16) | ((uint32_t)hdr[3] << 24);
        if (out_edc != expected) {
            if (err && err_size) snprintf(err, err_size, "ECM checksum mismatch (got %08x, expected %08x)", out_edc, expected);
            goto done;
        }
    }

    if (fclose(out) != 0) {
        out = NULL;
        if (err && err_size) snprintf(err, err_size, "flush failed: %s", strerror(errno));
        goto done;
    }
    out = NULL;
    if (rename_over(tmp_path, out_path) != 0) {
        if (err && err_size) snprintf(err, err_size, "rename failed: %s", strerror(errno));
        goto done;
    }
    ok = 1;

done:
    free(copy_buf);
    if (out) fclose(out);
    if (!ok && tmp_created) remove(tmp_path);
    if (in) fclose(in);
    return ok ? 0 : -1;
}
