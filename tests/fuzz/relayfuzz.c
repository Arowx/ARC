/* ARC 0.10.99: the relay, fed with hostile players. Built and run by tools/fuzz.py with fuzz.c (see there). The input is a row of steps:
   u8 what, u8 who, u16 length (little endian), that many bytes. what: below 100 a message of that type from player who & 7; 100 raw bytes; 101 a UDP
   packet; 102 a new connection there (its link breaks); 103 a HELLO that is mostly right; 104 the same by name, coming back; 200 and up: time passes.
   who & 8: its link starts as a WebSocket. */
#define main arc__relay_main
#include "../../tools/arc_relay/arc_relay.c"
#undef main
static double f_now = 100;
static void f_open(int i, bool ws) {
    if (C[i].state != CS_FREE) c_free(i, "fuzz", f_now);
    rconn *c = &C[i]; memset(c, 0, sizeof *c); c->fd = RBAD; snprintf(c->ip, sizeof c->ip, "10.0.0.%d", i); c->state = CS_START; c->opened = c->last_recv = c->tok_at = f_now; c->room = c->slot = -1; c->ping_ms = -1;
    c->tok_msgs = CFG.rate_msgs * 10.0; c->tok_bytes = CFG.rate_bytes * 8.0; IPS[ip_slot(c->ip)].conns++; STAT.conns_now++;
    if (ws) { static const char R[] = "GET / HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n"; nb_put(&c->in, R, sizeof R - 1); on_bytes(i, f_now); }
}
static void f_flush(void) { for (int i = 0; i < NC; i++) if (C[i].state != CS_FREE) { rconn *c = &C[i]; c->out.n = 0; c->out_base = 0; if (c->dg_n) dgram_release(c); if (c->vq_n) voice_release(c, f_now); c->out.n = 0; } }
static void f_in(int i, const uint8_t *d, size_t n) {
    rconn *c = &C[i]; if (c->state == CS_FREE) return;
    c->last_recv = f_now;
    if (c->proto == P_WS) { uint8_t h[14]; static const uint8_t M[4] = { 1, 2, 3, 4 }; size_t k = ncore_ws_header(h, WS_BINARY, n, M); nb_put(&c->in, h, k); size_t at = c->in.n; nb_put(&c->in, d, n); ncore_ws_mask(c->in.b + at, n, M); }
    else nb_put(&c->in, d, n);
    on_bytes(i, f_now);
}
static void f_msg(int i) { m_finish(); static uint8_t b[sizeof g_msg.b]; size_t n = g_msg.n; memcpy(b, g_msg.b, n); f_in(i, b, n); }
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    if (!C) { NC = 8; NR = 4; C = (rconn *)calloc((size_t)NC, sizeof *C); RM = (rroom *)calloc((size_t)NR, sizeof *RM); for (int i = 0; i < NC; i++) { C[i].fd = RBAD; C[i].room = C[i].slot = -1; } CFG.max_rooms = NR; CFG.max_conns = NC; }
    CFG.seed = 5; rnd_seed(); g_deal.init = false; g_deal.n = 0; memset(IPS, 0, sizeof IPS); g_t0 = f_now;
    for (int k = 0; n >= 4 && k < 96; k++) {
        int what = d[0], who = d[1], i = who & 7; size_t len = (size_t)d[2] | (size_t)d[3] << 8; d += 4; n -= 4; if (len > n) len = n;
        if (what >= 200) { f_now += (what - 199) * 0.5; housekeeping(f_now); }
        else if (what == 101) udp_datagram(d, (int)len, htonl(0x0A000000u + (uint32_t)i), (uint16_t)(1000 + i), f_now);
        else if (what == 102) f_open(i, (who & 8) != 0);
        else if (what == 103 || what == 104) {
            if (C[i].state == CS_FREE) f_open(i, (who & 8) != 0);
            ncore_hello h; memset(&h, 0, sizeof h); h.magic = NET_MAGIC; h.proto = NET_PROTO; snprintf(h.arcv, sizeof h.arcv, "1"); snprintf(h.game, sizeof h.game, "g"); snprintf(h.name, sizeof h.name, "p%d", i);
            uint8_t o = len ? d[0] : 0; h.token = 10u + (uint64_t)i + (what == 104 ? 100u : 0u); h.key = (o & 16) ? 10u + (uint64_t)i : 0; h.max_players = 2 + (o >> 5); h.flags = (o & 1 ? NCORE_HELLO_KEYS : 0) | (o & 2 ? NCORE_HELLO_RESTORE : 0);
            int ri = -1; for (int r = 0; r < NR; r++) if (RM[r].used) ri = r;
            h.op = (o & 4) || ri < 0 ? (o & 2 ? NCORE_OP_JOIN : NCORE_OP_CREATE) : NCORE_OP_JOIN; snprintf(h.room, sizeof h.room, "%s", ri >= 0 && !(o & 4) ? RM[ri].code : "K7QF"); if (o & 2) { h.session = 99; h.last = 3; } if (o & 8 && ri >= 0) h.session = RM[ri].session;
            ncore_hello_write(&h); f_msg(i);
        }
        else if (what == 100) f_in(i, d, len);
        else if (what < 100) { m_begin(what); m_bytes(d, len); f_msg(i); }
        f_flush(); d += len; n -= len;
    }
    for (int i = 0; i < NC; i++) c_free(i, "end", f_now);
    for (int r = 0; r < NR; r++) if (RM[r].used) room_free(&RM[r], "end");
    f_now += 100; return 0;
}
