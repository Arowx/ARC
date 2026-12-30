/* ARC 0.10.87 sealing for voice chat: X25519 (RFC 7748) to agree on a key, ChaCha20-Poly1305 (RFC 8439) to seal with it. Small and plain rather than
 * fast (a key agreement takes well under a millisecond, a voice packet a few microseconds); no secret-dependent branches or table look-ups.
 * tests/test_v1087_voice.c checks it against the RFCs' own examples. */
#if !defined(ARC__SEAL_ONLY)   /* (the self-test includes this file by itself, without the system's headers) */
#if defined(__EMSCRIPTEN__)
int getentropy(void *, size_t);   /* (unistd.h hides it from strict C11) */
#endif
static bool sl_random(void *out, size_t n) {   /* the system's own randomness; false: none to be had (then nothing is sealed) */
#if defined(_WIN32)
    typedef BOOLEAN (APIENTRY *gen_fn)(PVOID, ULONG); HMODULE m = LoadLibraryA("advapi32.dll"); gen_fn g = m ? (gen_fn)(void *)GetProcAddress(m, "SystemFunction036") : NULL;   /* RtlGenRandom */
    return g && g(out, (ULONG)n);
#elif defined(__EMSCRIPTEN__)
    return n <= 256 && getentropy(out, n) == 0;
#else
    FILE *f = fopen("/dev/urandom", "rb"); if (!f) return false;
    bool ok = fread(out, 1, n, f) == n; fclose(f); return ok;
#endif
}
#endif
#if !defined(ARC__SEAL_ONLY)
bool arc__random_bytes(void *out, size_t n) { return sl_random(out, n); }
#endif
static uint32_t sl_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void sl_put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

/* ---- X25519: numbers of 16 limbs of 16 bits (after TweetNaCl, public domain) ---- */
typedef int64_t sl_fe[16];
static void sl_carry(sl_fe o) { for (int i = 0; i < 16; i++) { o[i] += (int64_t)1 << 16; int64_t c = o[i] >> 16; o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15); o[i] -= c * 65536; } }
static void sl_swap(sl_fe p, sl_fe q, int b) { int64_t c = ~((int64_t)b - 1); for (int i = 0; i < 16; i++) { int64_t t = c & (p[i] ^ q[i]); p[i] ^= t; q[i] ^= t; } }
static void sl_pack(uint8_t *o, const sl_fe n) {
    sl_fe m, t; memcpy(t, n, sizeof t); sl_carry(t); sl_carry(t); sl_carry(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed; for (int i = 1; i < 15; i++) { m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1); m[i - 1] &= 0xffff; }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1); int b = (int)((m[15] >> 16) & 1); m[14] &= 0xffff; sl_swap(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++) { o[2 * i] = (uint8_t)(t[i] & 0xff); o[2 * i + 1] = (uint8_t)(t[i] >> 8); }
}
static void sl_add(sl_fe o, const sl_fe a, const sl_fe b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void sl_sub(sl_fe o, const sl_fe a, const sl_fe b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
static void sl_mul(sl_fe o, const sl_fe a, const sl_fe b) {
    int64_t t[31] = { 0 }; for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    memcpy(o, t, sizeof(sl_fe)); sl_carry(o); sl_carry(o);
}
static void sl_x25519(uint8_t out[32], const uint8_t secret[32], const uint8_t point[32]) {
    static const sl_fe k121665 = { 0xDB41, 1 }; uint8_t z[32]; memcpy(z, secret, 32); z[31] = (uint8_t)((z[31] & 127) | 64); z[0] &= 248;
    sl_fe x, a = { 1 }, b, c = { 0 }, d = { 1 }, e, f; for (int i = 0; i < 16; i++) x[i] = point[2 * i] + ((int64_t)point[2 * i + 1] << 8);
    x[15] &= 0x7fff; memcpy(b, x, sizeof b);
    for (int i = 254; i >= 0; i--) {
        int r = (z[i >> 3] >> (i & 7)) & 1; sl_swap(a, b, r); sl_swap(c, d, r);
        sl_add(e, a, c); sl_sub(a, a, c); sl_add(c, b, d); sl_sub(b, b, d); sl_mul(d, e, e); sl_mul(f, a, a); sl_mul(a, c, a); sl_mul(c, b, e);
        sl_add(e, a, c); sl_sub(a, a, c); sl_mul(b, a, a); sl_sub(c, d, f); sl_mul(a, c, k121665); sl_add(a, a, d); sl_mul(c, c, a); sl_mul(a, d, f); sl_mul(d, b, x); sl_mul(b, e, e);
        sl_swap(a, b, r); sl_swap(c, d, r);
    }
    sl_fe v; memcpy(v, c, sizeof v); for (int i = 253; i >= 0; i--) { sl_mul(v, v, v); if (i != 2 && i != 4) sl_mul(v, v, c); }   /* 1 / c */
    sl_mul(a, a, v); sl_pack(out, a);
}

/* ---- ChaCha20 and Poly1305 ---- */
static uint32_t sl_rol(uint32_t x, int k) { return x << k | x >> (32 - k); }
static void sl_quarter(uint32_t *s, int a, int b, int c, int d) {
    s[a] += s[b]; s[d] = sl_rol(s[d] ^ s[a], 16); s[c] += s[d]; s[b] = sl_rol(s[b] ^ s[c], 12); s[a] += s[b]; s[d] = sl_rol(s[d] ^ s[a], 8); s[c] += s[d]; s[b] = sl_rol(s[b] ^ s[c], 7);
}
static void sl_rounds(uint32_t *s) { for (int i = 0; i < 10; i++) { for (int k = 0; k < 4; k++) sl_quarter(s, k, 4 + k, 8 + k, 12 + k); for (int k = 0; k < 4; k++) sl_quarter(s, k, 4 + (k + 1) % 4, 8 + (k + 2) % 4, 12 + (k + 3) % 4); } }
static void sl_state(uint32_t *s, const uint8_t key[32]) { s[0] = 0x61707865u; s[1] = 0x3320646eu; s[2] = 0x79622d32u; s[3] = 0x6b206574u; for (int i = 0; i < 8; i++) s[4 + i] = sl_le32(key + 4 * i); }
static void sl_chacha(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t *d, size_t n) {   /* d ^= the stream */
    uint32_t s[16], w[16]; uint8_t b[64]; sl_state(s, key); s[12] = counter; for (int i = 0; i < 3; i++) s[13 + i] = sl_le32(nonce + 4 * i);
    for (size_t at = 0; at < n; at += 64, s[12]++) { memcpy(w, s, sizeof w); sl_rounds(w); for (int i = 0; i < 16; i++) sl_put32(b + 4 * i, w[i] + s[i]); for (size_t i = 0; i < 64 && at + i < n; i++) d[at + i] ^= b[i]; }
}
static void sl_hchacha(uint8_t out[32], const uint8_t key[32], const uint8_t in[16]) {   /* a key from a key */
    uint32_t s[16]; sl_state(s, key); for (int i = 0; i < 4; i++) s[12 + i] = sl_le32(in + 4 * i);
    sl_rounds(s); for (int i = 0; i < 4; i++) { sl_put32(out + 4 * i, s[i]); sl_put32(out + 16 + 4 * i, s[12 + i]); }
}
typedef struct { uint32_t r[5], h[5], pad[4]; } sl_poly;
static void sl_poly_init(sl_poly *p, const uint8_t key[32]) {
    memset(p, 0, sizeof *p); p->r[0] = sl_le32(key) & 0x3ffffff; p->r[1] = (sl_le32(key + 3) >> 2) & 0x3ffff03; p->r[2] = (sl_le32(key + 6) >> 4) & 0x3ffc0ff; p->r[3] = (sl_le32(key + 9) >> 6) & 0x3f03fff; p->r[4] = (sl_le32(key + 12) >> 8) & 0x00fffff;
    for (int i = 0; i < 4; i++) p->pad[i] = sl_le32(key + 16 + 4 * i);
}
static void sl_poly_add(sl_poly *p, const uint8_t *m, size_t n) {   /* padded with zeros to 16 bytes, as the seal wants it */
    uint32_t *h = p->h; const uint32_t *r = p->r;
    for (size_t at = 0; at < n; at += 16) {
        uint8_t b[16] = { 0 }; memcpy(b, m + at, n - at < 16 ? n - at : 16);
        h[0] += sl_le32(b) & 0x3ffffff; h[1] += (sl_le32(b + 3) >> 2) & 0x3ffffff; h[2] += (sl_le32(b + 6) >> 4) & 0x3ffffff; h[3] += (sl_le32(b + 9) >> 6) & 0x3ffffff; h[4] += (sl_le32(b + 12) >> 8) | (1u << 24);
        uint64_t d[5]; for (int i = 0; i < 5; i++) { d[i] = 0; for (int j = 0; j < 5; j++) d[i] += (uint64_t)h[j] * (i >= j ? r[i - j] : r[5 + i - j] * 5); }
        uint32_t c = 0; for (int i = 0; i < 5; i++) { d[i] += c; c = (uint32_t)(d[i] >> 26); h[i] = (uint32_t)d[i] & 0x3ffffff; }
        h[0] += c * 5; h[1] += h[0] >> 26; h[0] &= 0x3ffffff;
    }
}
static void sl_poly_end(sl_poly *p, uint8_t tag[16]) {
    uint32_t *h = p->h, g[5], c = h[1] >> 26; h[1] &= 0x3ffffff;
    for (int i = 2; i < 5; i++) { h[i] += c; c = h[i] >> 26; h[i] &= 0x3ffffff; }
    h[0] += c * 5; c = h[0] >> 26; h[0] &= 0x3ffffff; h[1] += c;
    c = 5; for (int i = 0; i < 5; i++) { g[i] = h[i] + c; c = g[i] >> 26; g[i] &= 0x3ffffff; }
    uint32_t mask = 0u - c;   /* (h + 5 reached 2^130: h was not below the prime) */
    for (int i = 0; i < 5; i++) h[i] = (h[i] & ~mask) | (g[i] & mask);
    uint32_t w[4] = { h[0] | h[1] << 26, h[1] >> 6 | h[2] << 20, h[2] >> 12 | h[3] << 14, h[3] >> 18 | h[4] << 8 }; uint64_t f = 0;
    for (int i = 0; i < 4; i++) { f += (uint64_t)w[i] + p->pad[i]; sl_put32(tag + 4 * i, (uint32_t)f); f >>= 32; }
}
static void sl_tag(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *ad, size_t adn, const uint8_t *d, size_t n, uint8_t tag[16]) {
    uint8_t k[64] = { 0 }, len[16] = { 0 }; sl_poly p; sl_chacha(key, 0, nonce, k, 64); sl_poly_init(&p, k);
    sl_put32(len, (uint32_t)adn); sl_put32(len + 8, (uint32_t)n); sl_poly_add(&p, ad, adn); sl_poly_add(&p, d, n); sl_poly_add(&p, len, 16); sl_poly_end(&p, tag);
}
/* d[0..n) in place, the 16 bytes after it become the tag */
static void sl_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *ad, size_t adn, uint8_t *d, size_t n) { sl_chacha(key, 1, nonce, d, n); sl_tag(key, nonce, ad, adn, d, n, d + n); }
/* n counts the tag; false (and d untouched) when it was sealed with something else, or changed on the way */
static bool sl_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *ad, size_t adn, uint8_t *d, size_t n) {
    uint8_t t[16]; unsigned bad = 0; if (n < 16) return false;
    sl_tag(key, nonce, ad, adn, d, n - 16, t); for (int i = 0; i < 16; i++) bad |= (unsigned)(t[i] ^ d[n - 16 + (size_t)i]);
    if (bad) return false;
    sl_chacha(key, 1, nonce, d, n - 16); return true;
}
