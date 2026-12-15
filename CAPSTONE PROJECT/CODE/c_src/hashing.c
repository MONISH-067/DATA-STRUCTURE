#include "hashing.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static FILE *ddd_fopen_rb(const char *utf8_path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, NULL, 0);
    if (wlen <= 0) return fopen(utf8_path, "rb");
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath) return fopen(utf8_path, "rb");
    MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wpath, wlen);
    FILE *fp = _wfopen(wpath, L"rb");
    free(wpath);
    return fp;
}
#else
static FILE *ddd_fopen_rb(const char *utf8_path) {
    return fopen(utf8_path, "rb");
}
#endif

HashAlgorithm parse_hash_algorithm(const char *name) {
    if (!name) return HASH_ALGO_SHA256;
    char buf[16];
    size_t i = 0;
    for (; name[i] && i < sizeof(buf) - 1; i++) {
        buf[i] = (char)tolower((unsigned char)name[i]);
    }
    buf[i] = '\0';
    if (strcmp(buf, "md5") == 0) return HASH_ALGO_MD5;
    if (strcmp(buf, "sha1") == 0) return HASH_ALGO_SHA1;
    return HASH_ALGO_SHA256;
}

const char *hash_algorithm_name(HashAlgorithm algo) {
    switch (algo) {
        case HASH_ALGO_MD5:  return "md5";
        case HASH_ALGO_SHA1: return "sha1";
        default:             return "sha256";
    }
}

void bytes_to_hex(const uint8_t *bytes, size_t len, char *out_hex) {
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out_hex[i * 2]     = hex[(bytes[i] >> 4) & 0x0F];
        out_hex[i * 2 + 1] = hex[bytes[i] & 0x0F];
    }
    out_hex[len * 2] = '\0';
}

/* ====================================================================== */
/*  SHA-256 (FIPS 180-4)                                                  */
/* ====================================================================== */
typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} Sha256Ctx;

#define ROTR32(a, b) (((a) >> (b)) | ((a) << (32 - (b))))
#define ROTL32(a, b) (((a) << (b)) | ((a) >> (32 - (b))))

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static void sha256_transform(Sha256Ctx *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0, j = 0; i < 16; i++, j += 4) {
        m[i] = ((uint32_t)data[j] << 24) | ((uint32_t)data[j + 1] << 16) |
               ((uint32_t)data[j + 2] << 8) | ((uint32_t)data[j + 3]);
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROTR32(m[i - 15], 7) ^ ROTR32(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = ROTR32(m[i - 2], 17) ^ ROTR32(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROTR32(e, 6) ^ ROTR32(e, 11) ^ ROTR32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + m[i];
        uint32_t S0 = ROTR32(a, 2) ^ ROTR32(a, 13) ^ ROTR32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(Sha256Ctx *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667; ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372; ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f; ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab; ctx->state[7] = 0x5be0cd19;
}

static void sha256_update(Sha256Ctx *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(Sha256Ctx *ctx, uint8_t hash[32]) {
    size_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->data[i++] = 0x80;
        while (i < 56) ctx->data[i++] = 0x00;
    } else {
        ctx->data[i++] = 0x80;
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
    for (int k = 0; k < 8; k++) {
        ctx->data[63 - k] = (uint8_t)(ctx->bitlen >> (k * 8));
    }
    sha256_transform(ctx, ctx->data);
    for (int k = 0; k < 8; k++) {
        hash[k * 4]     = (uint8_t)((ctx->state[k] >> 24) & 0xff);
        hash[k * 4 + 1] = (uint8_t)((ctx->state[k] >> 16) & 0xff);
        hash[k * 4 + 2] = (uint8_t)((ctx->state[k] >> 8) & 0xff);
        hash[k * 4 + 3] = (uint8_t)(ctx->state[k] & 0xff);
    }
}

void sha256_bytes(const uint8_t *data, size_t len, uint8_t out32[32]) {
    Sha256Ctx ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, data, len);
    sha256_final(&ctx, out32);
}

/* ====================================================================== */
/*  MD5 (RFC 1321)                                                        */
/* ====================================================================== */
typedef struct {
    uint32_t state[4];
    uint64_t bitlen;
    uint8_t buffer[64];
    size_t datalen;
} Md5Ctx;

static const uint32_t MD5_S[64] = {
    7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
    5, 9,14,20, 5, 9,14,20, 5, 9,14,20, 5, 9,14,20,
    4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
    6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
};

static const uint32_t MD5_K[64] = {
    0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
    0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
    0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
    0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
    0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
    0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
    0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
    0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
};

static void md5_transform(Md5Ctx *ctx, const uint8_t block[64]) {
    uint32_t M[16];
    for (int i = 0; i < 16; i++) {
        M[i] = (uint32_t)block[i * 4] | ((uint32_t)block[i * 4 + 1] << 8) |
               ((uint32_t)block[i * 4 + 2] << 16) | ((uint32_t)block[i * 4 + 3] << 24);
    }
    uint32_t A = ctx->state[0], B = ctx->state[1], C = ctx->state[2], D = ctx->state[3];
    for (int i = 0; i < 64; i++) {
        uint32_t F, g;
        if (i < 16) { F = (B & C) | ((~B) & D); g = (uint32_t)i; }
        else if (i < 32) { F = (D & B) | ((~D) & C); g = (uint32_t)((5 * i + 1) % 16); }
        else if (i < 48) { F = B ^ C ^ D; g = (uint32_t)((3 * i + 5) % 16); }
        else { F = C ^ (B | (~D)); g = (uint32_t)((7 * i) % 16); }
        F = F + A + MD5_K[i] + M[g];
        A = D; D = C; C = B; B = B + ROTL32(F, MD5_S[i]);
    }
    ctx->state[0] += A; ctx->state[1] += B; ctx->state[2] += C; ctx->state[3] += D;
}

static void md5_init(Md5Ctx *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x67452301; ctx->state[1] = 0xefcdab89;
    ctx->state[2] = 0x98badcfe; ctx->state[3] = 0x10325476;
}

static void md5_update(Md5Ctx *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        ctx->buffer[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            md5_transform(ctx, ctx->buffer);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void md5_final(Md5Ctx *ctx, uint8_t out[16]) {
    size_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->buffer[i++] = 0x80;
        while (i < 56) ctx->buffer[i++] = 0x00;
    } else {
        ctx->buffer[i++] = 0x80;
        while (i < 64) ctx->buffer[i++] = 0x00;
        md5_transform(ctx, ctx->buffer);
        memset(ctx->buffer, 0, 56);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
    for (int k = 0; k < 8; k++) {
        ctx->buffer[56 + k] = (uint8_t)((ctx->bitlen >> (k * 8)) & 0xff);
    }
    md5_transform(ctx, ctx->buffer);
    for (int k = 0; k < 4; k++) {
        out[k * 4]     = (uint8_t)(ctx->state[k] & 0xff);
        out[k * 4 + 1] = (uint8_t)((ctx->state[k] >> 8) & 0xff);
        out[k * 4 + 2] = (uint8_t)((ctx->state[k] >> 16) & 0xff);
        out[k * 4 + 3] = (uint8_t)((ctx->state[k] >> 24) & 0xff);
    }
}

void md5_bytes(const uint8_t *data, size_t len, uint8_t out16[16]) {
    Md5Ctx ctx;
    md5_init(&ctx);
    md5_update(&ctx, data, len);
    md5_final(&ctx, out16);
}

/* ====================================================================== */
/*  SHA-1 (FIPS 180-4)                                                    */
/* ====================================================================== */
typedef struct {
    uint32_t state[5];
    uint64_t bitlen;
    uint8_t buffer[64];
    size_t datalen;
} Sha1Ctx;

static void sha1_transform(Sha1Ctx *ctx, const uint8_t block[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | ((uint32_t)block[i * 4 + 3]);
    }
    for (int i = 16; i < 80; i++) {
        w[i] = ROTL32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2];
    uint32_t d = ctx->state[3], e = ctx->state[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5a827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
        else { f = b ^ c ^ d; k = 0xca62c1d6; }
        uint32_t temp = ROTL32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = ROTL32(b, 30); b = a; a = temp;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c;
    ctx->state[3] += d; ctx->state[4] += e;
}

static void sha1_init(Sha1Ctx *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x67452301; ctx->state[1] = 0xefcdab89;
    ctx->state[2] = 0x98badcfe; ctx->state[3] = 0x10325476;
    ctx->state[4] = 0xc3d2e1f0;
}

static void sha1_update(Sha1Ctx *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        ctx->buffer[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha1_transform(ctx, ctx->buffer);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha1_final(Sha1Ctx *ctx, uint8_t out[20]) {
    size_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->buffer[i++] = 0x80;
        while (i < 56) ctx->buffer[i++] = 0x00;
    } else {
        ctx->buffer[i++] = 0x80;
        while (i < 64) ctx->buffer[i++] = 0x00;
        sha1_transform(ctx, ctx->buffer);
        memset(ctx->buffer, 0, 56);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
    for (int k = 0; k < 8; k++) {
        ctx->buffer[63 - k] = (uint8_t)(ctx->bitlen >> (k * 8));
    }
    sha1_transform(ctx, ctx->buffer);
    for (int k = 0; k < 5; k++) {
        out[k * 4]     = (uint8_t)((ctx->state[k] >> 24) & 0xff);
        out[k * 4 + 1] = (uint8_t)((ctx->state[k] >> 16) & 0xff);
        out[k * 4 + 2] = (uint8_t)((ctx->state[k] >> 8) & 0xff);
        out[k * 4 + 3] = (uint8_t)(ctx->state[k] & 0xff);
    }
}

void sha1_bytes(const uint8_t *data, size_t len, uint8_t out20[20]) {
    Sha1Ctx ctx;
    sha1_init(&ctx);
    sha1_update(&ctx, data, len);
    sha1_final(&ctx, out20);
}

/* ====================================================================== */
/*  File Hashing Functions                                                */
/* ====================================================================== */
typedef union {
    Sha256Ctx sha256;
    Md5Ctx md5;
    Sha1Ctx sha1;
} AnyHashCtx;

static void any_init(AnyHashCtx *u, HashAlgorithm algo) {
    if (algo == HASH_ALGO_MD5) md5_init(&u->md5);
    else if (algo == HASH_ALGO_SHA1) sha1_init(&u->sha1);
    else sha256_init(&u->sha256);
}

static void any_update(AnyHashCtx *u, HashAlgorithm algo, const uint8_t *data, size_t len) {
    if (algo == HASH_ALGO_MD5) md5_update(&u->md5, data, len);
    else if (algo == HASH_ALGO_SHA1) sha1_update(&u->sha1, data, len);
    else sha256_update(&u->sha256, data, len);
}

static void any_final_hex(AnyHashCtx *u, HashAlgorithm algo, char *out_hex) {
    uint8_t digest[32];
    size_t dlen = 32;
    if (algo == HASH_ALGO_MD5) { md5_final(&u->md5, digest); dlen = 16; }
    else if (algo == HASH_ALGO_SHA1) { sha1_final(&u->sha1, digest); dlen = 20; }
    else { sha256_final(&u->sha256, digest); dlen = 32; }
    bytes_to_hex(digest, dlen, out_hex);
}

int compute_quick_hash(const char *file_path, HashAlgorithm algo, char *out_hex, char *err_buf, size_t err_sz) {
    FILE *fp = ddd_fopen_rb(file_path);
    if (!fp) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Cannot hash %s", file_path);
        return -1;
    }
    uint8_t buf[DDD_QUICK_HASH_SIZE];
    size_t n = fread(buf, 1, DDD_QUICK_HASH_SIZE, fp);
    int read_err = ferror(fp);
    fclose(fp);
    if (read_err) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Read error hashing %s", file_path);
        return -1;
    }
    AnyHashCtx ctx;
    any_init(&ctx, algo);
    any_update(&ctx, algo, buf, n);
    any_final_hex(&ctx, algo, out_hex);
    return 0;
}

int compute_full_hash(const char *file_path, HashAlgorithm algo, char *out_hex, char *err_buf, size_t err_sz, const volatile int *stop_flag) {
    FILE *fp = ddd_fopen_rb(file_path);
    if (!fp) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Cannot hash %s", file_path);
        return -1;
    }
    uint8_t *buf = (uint8_t *)malloc(DDD_CHUNK_SIZE);
    if (!buf) {
        fclose(fp);
        return -1;
    }
    AnyHashCtx ctx;
    any_init(&ctx, algo);
    while (1) {
        if (stop_flag && *stop_flag) {
            free(buf);
            fclose(fp);
            return -2;
        }
        size_t n = fread(buf, 1, DDD_CHUNK_SIZE, fp);
        if (n > 0) any_update(&ctx, algo, buf, n);
        if (n < DDD_CHUNK_SIZE) break;
    }
    int read_err = ferror(fp);
    free(buf);
    fclose(fp);
    if (read_err) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "Read error hashing %s", file_path);
        return -1;
    }
    any_final_hex(&ctx, algo, out_hex);
    return 0;
}
