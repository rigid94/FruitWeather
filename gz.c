// gz.c - gzip unpacking and PNG reading with stb_image (public domain, vendor/stb): fetch.h.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "fetch.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#define STBI_ASSERT(x) ((void)0)
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include "vendor/stb/stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static uint32_t crc(const uint8_t *p, size_t n) {
    uint32_t t[256], c = ~0u;
    for (uint32_t i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k >> 1 ^ (k & 1 ? 0xEDB88320u : 0); t[i] = k; }
    while (n--) c = t[(c ^ *p++) & 255] ^ c >> 8;
    return ~c;
}
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
char *gunzip(const void *gz, size_t n, size_t max, size_t *len) {
    const uint8_t *p = gz; size_t at = 10; *len = 0;
    if (n < 18 || n > 1u << 30 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8 || p[3] & 0xe0) return NULL;
    size_t end = n - 8;
    if (p[3] & 4) { if (at + 2 > end) return NULL; at += 2u + p[at] + ((size_t)p[at + 1] << 8); }   // extra field
    for (int f = 8; f <= 16; f *= 2) if (p[3] & f) { while (at < end && p[at]) at++; at++; }          // name, comment
    if (p[3] & 2) at += 2;                                                                            // header check
    size_t size = le32(p + n - 4);                                                                    // (of one member: what servers send)
    if (at >= end || size > max) return NULL;
    char *out = malloc(size + 1); if (!out) return NULL;
    int got = stbi_zlib_decode_noheader_buffer(out, (int)size, (const char *)p + at, (int)(end - at));
    if (got < 0 || (size_t)got != size || crc((uint8_t *)out, size) != le32(p + n - 8)) { free(out); return NULL; }
    out[size] = 0; *len = size; return out;
}

unsigned char *png_rgba(const void *png, size_t n, int *w, int *h) {
    int c; if (n > (64u << 20)) return NULL;
    unsigned char *px = stbi_load_from_memory(png, (int)n, w, h, &c, 4);
    if (px && (*w <= 0 || *h <= 0 || *w > 4096 || *h > 4096)) { stbi_image_free(px); return NULL; }
    return px;
}
