#include "xa_sha256.h"

static const uint32_t constants[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

typedef struct {
    uint32_t state[8];
    uint64_t bit_count;
    uint8_t block[64];
    size_t used;
} sha256_context_t;

static uint32_t rotate_right(uint32_t value, unsigned count) {
    return (value >> count) | (value << (32u - count));
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void write_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void transform(sha256_context_t *ctx, const uint8_t block[64]) {
    uint32_t w[64];
    for (size_t i = 0; i < 16u; ++i) w[i] = read_be32(block + i * 4u);
    for (size_t i = 16u; i < 64u; ++i) {
        uint32_t s0 = rotate_right(w[i - 15u], 7u) ^ rotate_right(w[i - 15u], 18u) ^ (w[i - 15u] >> 3);
        uint32_t s1 = rotate_right(w[i - 2u], 17u) ^ rotate_right(w[i - 2u], 19u) ^ (w[i - 2u] >> 10);
        w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (size_t i = 0; i < 64u; ++i) {
        uint32_t s1 = rotate_right(e, 6u) ^ rotate_right(e, 11u) ^ rotate_right(e, 25u);
        uint32_t choice = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + choice + constants[i] + w[i];
        uint32_t s0 = rotate_right(a, 2u) ^ rotate_right(a, 13u) ^ rotate_right(a, 22u);
        uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + majority;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void update(sha256_context_t *ctx, const uint8_t *data, size_t length) {
    while (length != 0u) {
        size_t space = sizeof(ctx->block) - ctx->used;
        size_t chunk = length < space ? length : space;
        for (size_t i = 0; i < chunk; ++i) ctx->block[ctx->used + i] = data[i];
        ctx->used += chunk;
        data += chunk;
        length -= chunk;
        if (ctx->used == sizeof(ctx->block)) {
            transform(ctx, ctx->block);
            ctx->bit_count += 512u;
            ctx->used = 0u;
        }
    }
}

void xa_sha256_compute(const void *data, size_t length, uint8_t digest[32]) {
    if (digest == NULL) return;
    sha256_context_t ctx = {
        {0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
         0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u},
        0u, {0u}, 0u
    };
    if (data != NULL && length != 0u) update(&ctx, (const uint8_t *)data, length);
    ctx.bit_count += (uint64_t)ctx.used * 8u;
    ctx.block[ctx.used++] = 0x80u;
    if (ctx.used > 56u) {
        while (ctx.used < 64u) ctx.block[ctx.used++] = 0u;
        transform(&ctx, ctx.block);
        ctx.used = 0u;
    }
    while (ctx.used < 56u) ctx.block[ctx.used++] = 0u;
    for (unsigned i = 0u; i < 8u; ++i)
        ctx.block[56u + i] = (uint8_t)(ctx.bit_count >> (56u - i * 8u));
    transform(&ctx, ctx.block);
    for (size_t i = 0; i < 8u; ++i) write_be32(digest + i * 4u, ctx.state[i]);
}
