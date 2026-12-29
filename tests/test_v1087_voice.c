/* ARC 0.10.87 self-test: the seal against the examples in RFC 7748 and RFC 8439, the voice lanes of the mixer, voice offline. Included by test_core.c */
#define ARC__SEAL_ONLY   /* its own copy, without the system's random numbers: arc.c keeps these to itself */
#include "../src/arc_seal.c"
extern bool arc__audio_test_mode;
static void p87_hex(const char *s, uint8_t *o) { for (; *s; s += 2) { unsigned v = 0; sscanf(s, "%2x", &v); *o++ = (uint8_t)v; } }
static void v1087_tick(int f) {
    if (f != 18) return;
    uint8_t a[32], b[32], o[32], e[32], k[32], n[12], ad[12], d[160], t[16];
    p87_hex("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4", a); p87_hex("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c", b); p87_hex("c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552", e);
    sl_x25519(o, a, b); CHECK(!memcmp(o, e, 32));
    static const uint8_t nine[32] = { 9 }; uint8_t pa[32], pb[32], sa[32], sb[32]; for (int i = 0; i < 32; i++) { a[i] = (uint8_t)(i * 37 + 11); b[i] = (uint8_t)(i * 91 + 200); } sl_x25519(pa, a, nine); sl_x25519(pb, b, nine); sl_x25519(sa, a, pb); sl_x25519(sb, b, pa); CHECK(!memcmp(sa, sb, 32) && memcmp(sa, pa, 32));
    static const char say[] = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it."; size_t len = sizeof say - 1;
    p87_hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f", k); p87_hex("070000004041424344454647", n); p87_hex("50515253c0c1c2c3c4c5c6c7", ad); p87_hex("1ae10b594f09e26a7e902ecbd0600691", t);
    memcpy(d, say, len); sl_seal(k, n, ad, 12, d, len); CHECK(!memcmp(d + len, t, 16) && d[0] == 0xd3 && d[1] == 0x1a && memcmp(d, say, len));
    d[7] ^= 1; CHECK(!sl_open(k, n, ad, 12, d, len + 16)); d[7] ^= 1; ad[0] ^= 1; CHECK(!sl_open(k, n, ad, 12, d, len + 16)); ad[0] ^= 1; k[5] ^= 1; CHECK(!sl_open(k, n, ad, 12, d, len + 16)); k[5] ^= 1; CHECK(!sl_open(k, n, ad, 12, d, 15));
    CHECK(sl_open(k, n, ad, 12, d, len + 16) && !memcmp(d, say, len));
    p87_hex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", k); uint8_t in[16]; p87_hex("000000090000004a0000000031415927", in); p87_hex("82413b4227b27bfed30e42508a877d73a0f9e4d58a74a853c12ec41326d3ecdc", e); sl_hchacha(o, k, in); CHECK(!memcmp(o, e, 32));
    /* the mixer's lanes: left, right, a gain, and dry again */
    bool was = arc__audio_test_mode; arc__audio_test_mode = true; static float x[4800], mix[2 * 2048]; for (int i = 0; i < 4800; i++) x[i] = 0.5f * arc_sinf((float)i * 0.0576f);
    for (int i = 0; i < 40; i++) arc__audio_mix(mix, 2048);   /* (what the tests before this one left playing) */
    float vol = arc_bus_volume(ARC_BUS_VOICE); arc_set_bus_volume(ARC_BUS_VOICE, 1); arc_net_voice_set(3, 1, -1); arc__talk_push(3, x, 4800); CHECK(fabsf(arc__talk_queued(3) - 0.1f) < 0.001f);
    float l = 0, r = 0; arc__audio_mix(mix, 2048); for (int i = 0; i < 2048; i++) { l = arc_maxf(l, fabsf(mix[2 * i])); r = arc_maxf(r, fabsf(mix[2 * i + 1])); } CHECK(l > 0.2f && r < 0.25f * l && arc__talk_queued(3) < 0.06f);
    arc__audio_mix(mix, 2048); arc__audio_mix(mix, 2048); CHECK(arc__talk_queued(3) == 0); arc__talk_push(3, x, 4800); arc__talk_clear(3); l = 0; arc__audio_mix(mix, 2048); for (int i = 0; i < 4096; i++) l = arc_maxf(l, fabsf(mix[i])); CHECK(l < 0.1f && arc__talk_queued(3) == 0);
    arc_set_bus_volume(ARC_BUS_VOICE, vol); arc_net_voice_set(3, 1, 0); arc__audio_test_mode = was;
    CHECK(!arc_net_voice_open() && arc_net_voice_state() == ARC_VOICE_NO_MIC && !arc_net_voice_talking() && !arc_net_voice_heard(1)); arc_net_voice_talk(0xFFFF); arc_net_voice_mute(2, true); CHECK(arc_net_voice_muted(2) && !arc_net_voice_muted(99)); arc_net_voice_mute(2, false); arc_net_voice_close();
}
