/* ARC 0.10.87 live voice between the players of an online room: arc_net_voice_*. A side channel: nothing here is sequenced, recorded, hashed or part of
 * the game's state, and without arc_net_voice_open on some machine nothing is sent. Included by arc.c after arc_rollback.c.
 *
 * Talking: the microphone (arc_mic.c) -> 20 ms frames of speech (arc_speech.c), two to a packet, sealed (arc_seal.c) once with this machine's own key and
 * sent once, with the mask, to the relay, which copies it to those players only: by UDP while a match runs and this machine has it, else as M_VOICE
 * on the room's link, behind the match's datagrams and never more than 0.3 s old.
 * Keys (M_VKEY, on the link, passed on by the relay): HELLO = u8 1, u8 "answer me", 32 bytes X25519 public key; KEY = u8 2, 8 random bytes, the sender's
 * voice key sealed for one player. Opening the microphone sends HELLO to everyone; each answers with its own; then each gets the key. So the relay carries
 * voice it cannot read (it could only listen by taking part in the exchange, as somebody it is not).
 * Hearing: a buffer for each speaker that waits as long as the network is uneven (20 to 240 ms), frames that never came filled in, voice more than 0.3 s
 * late dropped, a backlog caught up by melting two frames into one; then a lane of its own in the mixer (ARC_BUS_VOICE).
 * A voice packet: u32 count (the nonce), sealed { u8 flags (1 first, 2 last), u8 frames, u8 bytes a frame, u32 number of the first frame, the frames }. */
#if !defined(ARC_NO_MIC) && !defined(ARC_NO_OPUS)
#define VC_KBPS 32
#define VC_FBYTES (VC_KBPS * 5 / 2)
#define VC_SLOTS 32
#define VC_LATE 0.3
typedef struct {
    uint8_t pub[32], pair[32], rx[32]; bool has_pub, has_rx, here; double asked;                       /* keys */
    float vol, pan; bool mute;
    op_celt *dec; struct { uint32_t f; uint8_t n; double at; uint8_t d[160]; } q[VC_SLOTS];
    bool playing, live, has_end; uint32_t next, top, end; double first_at, base, jit, late_since; int gap, over, lost_run;   /* base: the quickest a frame came, against its number */
    long long packets, lost, late, unread, stretched; float level; int delay_ms;
} vc_peer;
static struct {
    bool touched, open, init, no_random; uint64_t session; int local; uint8_t sec[32], pub[32], key[32]; uint32_t count;
    vc_peer p[NCORE_MAXP]; unsigned want, now_to, forced; double want_at, hang; bool first; uint32_t frame;
    sp_enc enc; int16_t pcm[SP_N]; int have; uint8_t pend[2 * VC_FBYTES]; int npend;
    struct { double at; int n; uint8_t d[NCORE_VOICE_MAX + 2]; } wait[6]; int nwait;                    /* for the link */
    long long sent, dropped; float x[SP_N], y[SP_N]; double last_frame, dt;
} VC;
static bool vc_live(void) { net_machine *N = NET; return N == &g_net0 && N->mode == MODE_CLIENT && N->online && N->conns[0].state == C_LIVE; }
static bool vc_can(void) { return vc_live() && (NET->caps & NCORE_CAP_VOICE) && !VC.no_random; }
static unsigned vc_others(void) { unsigned m = 0; for (int i = 0; i < NCORE_MAXP; i++) if (i != NET->local && NET->V.p[i].used && NET->V.p[i].connected) m |= 1u << i; return m; }
static void vc_silence(vc_peer *p, int who) { for (int i = 0; i < VC_SLOTS; i++) p->q[i].n = 0; p->playing = p->live = p->has_end = false; p->level = 0; arc__talk_clear(who); }

/* ---- keys ---- */
static void vc_hello(unsigned mask, bool ask) { if (!mask) return; m_begin(M_VKEY); m_u16(mask); m_u8(1); m_u8(ask ? 1 : 0); m_bytes(VC.pub, 32); conn_queue(&NET->conns[0]); }
static void vc_give_key(int to) {
    uint8_t b[8 + 32 + 16], nonce[12] = { 0 }; vc_peer *p = &VC.p[to]; if (!p->has_pub || !sl_random(b, 8)) return;
    memcpy(b + 8, VC.key, 32); nonce[0] = (uint8_t)VC.local; memcpy(nonce + 4, b, 8); sl_seal(p->pair, nonce, (const uint8_t *)"ARC voice key", 13, b + 8, 32);
    m_begin(M_VKEY); m_u16(1u << to); m_u8(2); m_bytes(b, sizeof b); conn_queue(&NET->conns[0]);
}
static void vc_key_in(int from, const uint8_t *d, size_t n) {
    if (!VC.init || !vc_can() || from < 0 || from >= NCORE_MAXP || from == VC.local || n < 2) return;
    vc_peer *p = &VC.p[from];
    if (d[0] == 1 && n == 34) {
        if (!p->has_pub || memcmp(p->pub, d + 2, 32)) {
            uint8_t shared[32]; unsigned any = 0; sl_x25519(shared, VC.sec, d + 2); for (int i = 0; i < 32; i++) any |= shared[i];
            if (!any) return;
            memcpy(p->pub, d + 2, 32); sl_hchacha(p->pair, shared, (const uint8_t *)"ARC voice pair 1"); p->has_pub = true; p->has_rx = false;
        }
        if (d[1]) vc_hello(1u << from, false);
        if (VC.open) vc_give_key(from);
    } else if (d[0] == 2 && n == 57 && p->has_pub) {
        uint8_t b[48], nonce[12] = { 0 }; nonce[0] = (uint8_t)from; memcpy(nonce + 4, d + 1, 8); memcpy(b, d + 9, 48);
        if (sl_open(p->pair, nonce, (const uint8_t *)"ARC voice key", 13, b, 48)) { memcpy(p->rx, b, 32); p->has_rx = true; }
    }
}
static void vc_session(void) {   /* a new room (or the first look at this one): new keys, nobody known */
    if (!vc_live()) { if (VC.init) { for (int i = 0; i < NCORE_MAXP; i++) vc_silence(&VC.p[i], i); if (!NET->online) VC.init = false; } VC.now_to = 0; VC.npend = VC.nwait = 0; return; }
    if (VC.init && VC.session == NET->session && VC.local == NET->local) return;
    for (int i = 0; i < NCORE_MAXP; i++) { op_celt *d = VC.p[i].dec; vc_silence(&VC.p[i], i); memset(&VC.p[i], 0, sizeof VC.p[i]); VC.p[i].dec = d; VC.p[i].vol = 1; arc__talk_gain(i, 1, 0); }
    VC.init = true; VC.session = NET->session; VC.local = NET->local; VC.now_to = VC.count = 0; VC.npend = VC.nwait = 0; VC.frame = 0;
    if (!(NET->caps & NCORE_CAP_VOICE)) { if (VC.open) { VC.open = false; arc_mic_close(); } return; }
    static const uint8_t nine[32] = { 9 };
    if (!sl_random(VC.sec, 32) || !sl_random(VC.key, 32)) { VC.no_random = true; printf("ARC log net voice: no source of random numbers, so no voice\n"); return; }
    sl_x25519(VC.pub, VC.sec, nine);
}

/* ---- hearing ---- */
static void vc_receive(int from, const uint8_t *in, int n) {
    double now = net_now();
    if (!VC.init || !vc_can() || from < 0 || from >= NCORE_MAXP || from == VC.local || n < 4 + 16 + 7 + 1 || n > NCORE_VOICE_MAX) return;
    vc_peer *p = &VC.p[from]; uint8_t b[NCORE_VOICE_MAX], nonce[12] = { 0 }, ad = (uint8_t)from; memcpy(b, in, (size_t)n); memcpy(nonce, b, 4);
    if (!p->has_rx || !sl_open(p->rx, nonce, &ad, 1, b + 4, (size_t)n - 4)) { p->unread++; if (now - p->asked > 0.5) { p->asked = now; vc_hello(1u << from, true); } return; }
    const uint8_t *q = b + 4; int flags = q[0], cnt = q[1], fb = q[2]; uint32_t f = sl_le32(q + 3);
    if (cnt < 1 || cnt > 4 || fb < 20 || fb > 160 || n - 4 - 16 != 7 + cnt * fb) return;
    p->packets++; if (p->mute) return;
    double trip = now - (double)(f + (uint32_t)cnt - 1) * 0.02;
    if (p->packets == 1 || trip < p->base) p->base = trip;
    double over = trip - p->base; if (over <= VC_LATE) p->jit = over > p->jit ? over : p->jit + (over - p->jit) * 0.02;
    if (over > VC_LATE) {   /* it hung somewhere: gone, not late. (A whole second of it: the way there has become longer) */
        p->late += cnt; if (p->late_since == 0) p->late_since = now;
        if (now - p->late_since < 1) return;
        p->base = trip; p->jit = 0;
    }
    p->late_since = 0;
    if (!p->live) { p->live = true; p->has_end = false; p->first_at = now; p->top = f; }
    if (p->playing && f + (uint32_t)cnt > p->next + VC_SLOTS) { p->lost += (long long)(f - p->next); vc_silence(p, from); p->live = true; p->first_at = now; p->top = f; }
    for (int i = 0; i < cnt; i++) {
        uint32_t k = f + (uint32_t)i; if (p->playing && (int32_t)(k - p->next) < 0) { p->late++; continue; }
        int s = (int)(k % VC_SLOTS); p->q[s].f = k; p->q[s].n = (uint8_t)fb; p->q[s].at = now; memcpy(p->q[s].d, q + 7 + i * fb, (size_t)fb); if ((int32_t)(k - p->top) > 0) p->top = k;
    }
    if (flags & 2) { p->has_end = true; p->end = f + (uint32_t)cnt; }
    if ((flags & 1) && p->has_end && (int32_t)(p->end - f) <= 0) p->has_end = false;   /* the next sentence has begun already */
}
static bool vc_frame_of(vc_peer *p, uint32_t f, float *out, double now) {
    int s = (int)(f % VC_SLOTS); bool ok = p->q[s].n && p->q[s].f == f;
    if (ok) { p->delay_ms = (int)((now - p->q[s].at) * 1000); ok = op_celt_frame(p->dec, p->q[s].d, p->q[s].n, out, SP_LM, 1, SP_END); p->q[s].n = 0; }
    return ok;
}
static void vc_play(vc_peer *p, int who, double now, float lead) {
    float low_ = arc_clampf(1.2f * (float)VC.dt, 0.025f, 0.3f);   /* the lane must not run dry before the next look */
    double wait = p->jit + 0.02; if (wait > 0.24) wait = 0.24;
    wait += (double)low_;
    if (!p->playing) {
        if (!p->live || (now - p->first_at < wait && !p->has_end)) return;
        uint32_t low = p->top; for (int i = 0; i < VC_SLOTS; i++) if (p->q[i].n && (int32_t)(p->q[i].f - low) < 0) low = p->q[i].f;
        if (!p->dec) p->dec = (op_celt *)arc__xalloc(sizeof(op_celt));
        op_celt_reset(p->dec, 1); p->next = low; p->playing = true; p->gap = 1; p->over = p->lost_run = 0;
    }
    for (int k = 0; k < 32 && p->playing && arc__talk_queued(who) < lead; k++) {
        int ahead = (int)(int32_t)(p->top + 1 - p->next); bool last = p->has_end && (int32_t)(p->next + 1 - p->end) >= 0;
        if (ahead * 0.02 > wait + 0.3) { uint32_t to = p->top + 1 - (uint32_t)(wait / 0.02 + 1); p->lost += (long long)(to - p->next); p->next = to; p->gap = 1; continue; }
        if (ahead <= 0) {                                    /* nothing here: over, or the network holds its breath */
            if (p->has_end && (int32_t)(p->next - p->end) >= 0) { p->playing = p->live = p->has_end = false; break; }
            if (arc__talk_queued(who) > low_) break;
            if (p->lost_run >= 4) { if (p->jit < 0.08) p->jit = 0.08; p->playing = p->live = p->has_end = false; break; }
            sp_lost(p->dec, VC.x, p->lost_run++); p->stretched++; arc__talk_push(who, VC.x, SP_N); continue;   /* stretched, not skipped: what comes a little late is still played */
        }
        float *x = VC.x; bool ok = vc_frame_of(p, p->next, x, now);
        if (ok) p->lost_run = 0; else { sp_lost(p->dec, x, p->lost_run++); p->lost++; }
        p->next++;
        p->over = ahead * 0.02 > wait + 0.05 ? p->over + 1 : 0;
        if (p->over > 12 && ahead > 1) {                     /* behind for a quarter of a second: two frames become one */
            p->over = 6; if (vc_frame_of(p, p->next, VC.y, now)) { for (int i = 0; i < SP_N; i++) { float t = (float)i / SP_N; x[i] += (VC.y[i] - x[i]) * t; } p->next++; }
        }
        if (p->gap) { for (int i = 0; i < 240; i++) x[i] *= (float)i / 240; p->gap = 0; }
        if (last) for (int i = 0; i < 480; i++) x[SP_N - 1 - i] *= (float)i / 480;
        float sum = 0; for (int i = 0; i < SP_N; i++) sum += x[i] * x[i];
        float l = arc_clampf((10 * log10f(sum / SP_N + 1e-9f) + 55) / 45, 0, 1); p->level = l > p->level ? l : arc_maxf(l, p->level - 0.05f);
        p->delay_ms += (int)(arc__talk_queued(who) * 1000);
        arc__talk_push(who, x, SP_N);
    }
    if (!p->playing) p->level = 0;
}

/* ---- talking ---- */
static void vc_send(int flags, uint32_t first) {
    net_machine *N = NET; int n = 7 + VC.npend * VC_FBYTES; uint8_t b[NCORE_UDP_HDR + 3 + NCORE_VOICE_MAX], *d = b + NCORE_UDP_HDR + 3, nonce[12] = { 0 }, ad = (uint8_t)VC.local;
    unsigned to = VC.now_to; if (!to || !VC.npend) { VC.npend = 0; return; }
    sl_put32(d, ++VC.count); memcpy(nonce, d, 4); d[4] = (uint8_t)flags; d[5] = (uint8_t)VC.npend; d[6] = VC_FBYTES; sl_put32(d + 7, first); memcpy(d + 11, VC.pend, (size_t)(VC.npend * VC_FBYTES));
    sl_seal(VC.key, nonce, &ad, 1, d + 4, (size_t)n); n += 4 + 16; VC.npend = 0; VC.sent++;
    net_rb *rb = N->rb;
    if (rb && rb->online && !rb->ws && rb->sock_ok && rb->peers_heard) {
        size_t h = rb_aru_head(b, NCORE_UDP_VOICE); b[h++] = (uint8_t)N->local; b[h++] = (uint8_t)(to & 255); b[h++] = (uint8_t)(to >> 8);
        rb_send_dgram(rb, rb->relay_ip, rb->relay_port, b, h + (size_t)n); return;
    }
    if (VC.nwait == 6) { memmove(VC.wait, VC.wait + 1, sizeof VC.wait[0] * 5); VC.nwait = 5; VC.dropped++; }
    VC.wait[VC.nwait].at = net_now(); VC.wait[VC.nwait].n = n + 2; VC.wait[VC.nwait].d[0] = (uint8_t)(to & 255); VC.wait[VC.nwait].d[1] = (uint8_t)(to >> 8); memcpy(VC.wait[VC.nwait].d + 2, d, (size_t)n); VC.nwait++;
}
static void vc_along(net_conn *c) {   /* with the match's datagrams, which have just been queued: a player without UDP has one link for both, and more packets on it would mean more that get lost and hold it up */
    if (NET != &g_net0) return;
    for (int k = 0; k < VC.nwait; k++) { if (net_now() - VC.wait[k].at > VC_LATE) { VC.dropped++; continue; } m_begin(M_VOICE); m_bytes(VC.wait[k].d, (size_t)VC.wait[k].n); conn_queue_along(c); }
    VC.nwait = 0;
}
static void vc_flush(double now) {
    net_conn *c = &NET->conns[0]; int k = 0;
    while (k < VC.nwait && now - VC.wait[k].at > VC_LATE) { k++; VC.dropped++; }
    bool match = NET->rb && NET->rb->ws && NET->rb->armed;   /* (then vc_along takes it, a tick later at most) */
    if (k < VC.nwait && !match && conn_keeps_up(c)) { for (; k < VC.nwait; k++) { m_begin(M_VOICE); m_bytes(VC.wait[k].d, (size_t)VC.wait[k].n); conn_queue(c); } conn_pump(c); }
    if (k) { memmove(VC.wait, VC.wait + k, sizeof VC.wait[0] * (size_t)(VC.nwait - k)); VC.nwait -= k; }
}
static void vc_pack(bool last) {   /* the frame in VC.pcm */
    for (int i = 0; i < SP_N; i++) VC.x[i] = i < VC.have ? (float)VC.pcm[i] / 32768 : 0;
    VC.have = 0; sp_enc_frame(&VC.enc, VC.x, VC.pend + VC.npend * VC_FBYTES, VC_FBYTES); VC.npend++; VC.frame++;
    if (VC.npend == 2 || last) { int k = VC.npend; vc_send((VC.first ? 1 : 0) | (last ? 2 : 0), VC.frame - (uint32_t)k); VC.first = false; }
}
static void vc_talk(double now) {
    unsigned m = VC.forced ? VC.forced : now - VC.want_at < 0.5 ? VC.want : 0;   /* (a game that stopped saying who, a menu say, has stopped talking) */
    int16_t old[480]; bool ready = VC.open && arc_mic_status() == ARC_MIC_READY;
    m = ready && vc_can() ? m & vc_others() : 0;
    if (!VC.now_to) {
        if (!m) { if (ready) while (arc_mic_read(old, 480) == 480) { } return; }
        while (arc_mic_read(old, 480) == 480) { }                                /* what was said before the key went down stays here */
        uint32_t t = (uint32_t)(now * 50) & 0x3FFFFFFFu; if ((int32_t)(t - VC.frame) > 0) VC.frame = t; else VC.frame++;   /* numbers follow the clock, over pauses too */
        sp_enc_reset(&VC.enc); VC.first = true; VC.have = VC.npend = 0; VC.now_to = m; VC.hang = 0;
    } else if (m && m != VC.now_to) { if (VC.npend) { int k = VC.npend; vc_send(VC.first ? 1 : 0, VC.frame - (uint32_t)k); VC.first = false; } VC.now_to = m; VC.hang = 0; }   /* what is packed goes where it was meant to */
    else if (!m && VC.hang == 0) VC.hang = now + 0.08;                           /* the key is up: the device still holds the last syllable */
    else if (m) VC.hang = 0;
    if (!ready) { VC.now_to = 0; VC.npend = 0; return; }
    int n; while ((n = arc_mic_read(VC.pcm + VC.have, SP_N - VC.have)) > 0) { VC.have += n; if (VC.have == SP_N) vc_pack(false); }
    if (VC.hang > 0 && now >= VC.hang) { vc_pack(true); VC.now_to = 0; VC.hang = 0; }
}
static void vc_frame(void) {
    if (NET != &g_net0) return;
    double now = net_now(); double dt = VC.last_frame > 0 ? now - VC.last_frame : 0.016; VC.last_frame = now; VC.dt = dt > VC.dt ? (dt < 0.3 ? dt : 0.3) : VC.dt + (dt - VC.dt) * 0.02;   /* the slowest frames of late */
    vc_session(); if (!VC.init || !vc_can()) { if (VC.touched) vc_talk(now); return; }
    unsigned here = vc_others(), fresh = 0;
    for (int i = 0; i < NCORE_MAXP; i++) {
        vc_peer *p = &VC.p[i]; bool h = here >> i & 1; if (h && !p->here) { p->asked = 0; } if (!h && p->here) { vc_silence(p, i); p->packets = 0; } p->here = h;
        if (h && VC.open && !p->has_pub && now - p->asked > 2) { p->asked = now; fresh |= 1u << i; }
    }
    vc_hello(fresh, true); vc_talk(now); vc_flush(now);
    float lead = arc_clampf(0.03f + 1.5f * (float)VC.dt, 0.05f, 0.45f);
    for (int i = 0; i < NCORE_MAXP; i++) if (VC.p[i].live || VC.p[i].playing) vc_play(&VC.p[i], i, now, lead);
}

/* ---- the API ---- */
static bool vc_quiet(void) { return g_resim || arc__sim_replaying(); }
bool arc_net_voice_open(void) {
    if (vc_quiet()) return false;
    VC.touched = true; if (NET->mode != MODE_OFFLINE && (vc_live() ? !vc_can() : !NET->online)) return false;   /* (still joining: open it; vc_session closes it should the relay be too old) */
    bool was = VC.open; VC.open = arc_mic_open(); if (!VC.open || was || !vc_can()) return VC.open;
    vc_session(); vc_hello(vc_others(), true); for (int i = 0; i < NCORE_MAXP; i++) if (VC.p[i].has_pub) vc_give_key(i);
    return true;
}
void arc_net_voice_close(void) { if (vc_quiet() || !VC.open) return; if (VC.now_to && VC.have) vc_pack(true); VC.open = false; VC.now_to = 0; VC.npend = 0; arc_mic_close(); }
arc_voice_state arc_net_voice_state(void) {
    if (NET->mode != MODE_OFFLINE && NET->status != ARC_NET_JOINING && !(NET->online && (NET->caps & NCORE_CAP_VOICE) && !VC.no_random)) return ARC_VOICE_UNSUPPORTED;
    return (arc_voice_state)arc_mic_status();   /* (the same names in the same order) */
}
float arc_net_voice_level(void) { return arc_mic_level(); }
void arc_net_voice_talk(uint32_t to_mask) { if (vc_quiet()) return; VC.want = to_mask & 0xFFFFu; VC.want_at = net_now(); }
bool arc_net_voice_talking(void) { return VC.now_to != 0; }
bool arc_net_voice_heard(int p) { return p >= 0 && p < NCORE_MAXP && VC.p[p].playing; }
void arc_net_voice_set(int p, float volume, float pan) { if (p < 0 || p >= NCORE_MAXP) return; VC.p[p].vol = arc_clampf(volume, 0, 4); VC.p[p].pan = arc_clampf(pan, -1, 1); arc__talk_gain(p, VC.p[p].vol, VC.p[p].pan); }
void arc_net_voice_mute(int p, bool mute) { if (p < 0 || p >= NCORE_MAXP) return; if (mute && !VC.p[p].mute) vc_silence(&VC.p[p], p); VC.p[p].mute = mute; }
bool arc_net_voice_muted(int p) { return p >= 0 && p < NCORE_MAXP && VC.p[p].mute; }
static bool vc_touched(void) { if (VC.touched) return true; for (int i = 0; i < NCORE_MAXP; i++) if (VC.p[i].packets || VC.p[i].unread) return true; return false; }
static void vc_dump(arc_json *j) {
    static const char *const S[] = { "off", "asking", "ready", "denied", "no_mic", "unsupported" };
    if (!vc_touched()) return;
    arc_json_obj_k(j, "voice"); arc_json_str_k(j, "state", S[arc_net_voice_state()]); arc_json_bool_k(j, "sending", VC.now_to != 0); arc_json_int_k(j, "to", (long long)VC.now_to); arc_json_num_k(j, "level", arc_net_voice_level());
    arc_json_int_k(j, "packets_sent", VC.sent); arc_json_int_k(j, "dropped", VC.dropped); arc_json_arr_k(j, "players");
    for (int i = 0; i < NCORE_MAXP; i++) if (NET->V.p[i].used && i != NET->local) {
        vc_peer *p = &VC.p[i]; arc_json_obj(j); arc_json_int_k(j, "player", i); arc_json_int_k(j, "packets", p->packets); arc_json_int_k(j, "lost", p->lost); arc_json_int_k(j, "late", p->late); arc_json_int_k(j, "stretched", p->stretched); arc_json_int_k(j, "unread", p->unread);
        arc_json_bool_k(j, "heard", p->playing); arc_json_num_k(j, "level", p->level); arc_json_int_k(j, "delay_ms", p->delay_ms); arc_json_int_k(j, "uneven_ms", (long long)(p->jit * 1000)); arc_json_bool_k(j, "key", p->has_rx); arc_json_bool_k(j, "muted", p->mute); arc_json_end(j);
    }
    arc_json_end(j); arc_json_end(j);
}
static void vc_agent(int argc, const char **argv) {   /* net voice open | close | MASK | mute P 0|1 | set P VOLUME PAN */
    const char *a = argc > 2 ? argv[2] : "";
    if (!strcmp(a, "open")) { bool ok = arc_net_voice_open(); printf(ok ? "ARC ok net voice open\n" : "ARC error net voice: not here (see `dump`: net.voice.state)\n"); }
    else if (!strcmp(a, "close")) { VC.forced = 0; arc_net_voice_close(); printf("ARC ok net voice close\n"); }
    else if (!strcmp(a, "mute") && argc > 3) { arc_net_voice_mute(atoi(argv[3]), argc < 5 || atoi(argv[4]) != 0); printf("ARC ok net voice mute\n"); }
    else if (!strcmp(a, "set") && argc > 4) { arc_net_voice_set(atoi(argv[3]), (float)atof(argv[4]), argc > 5 ? (float)atof(argv[5]) : 0); printf("ARC ok net voice set\n"); }
    else if (*a) { VC.touched = true; VC.forced = (unsigned)(!strncmp(a, "0b", 2) ? strtoul(a + 2, NULL, 2) : strtoul(a, NULL, 0)) & 0xFFFFu; if (!VC.forced) VC.want = 0; printf("ARC ok net voice %u\n", VC.forced); }
    else printf("ARC error net voice open | close | MASK | mute PLAYER 0|1 | set PLAYER VOLUME PAN\n");
}
static void vc_shutdown(void) { for (int i = 0; i < NCORE_MAXP; i++) { free(VC.p[i].dec); VC.p[i].dec = NULL; } }
#else
static void vc_frame(void) {}
static void vc_along(net_conn *c) { (void)c; }
static bool vc_touched(void) { return false; }
static void vc_receive(int from, const uint8_t *d, int n) { (void)from; (void)d; (void)n; }
static void vc_key_in(int from, const uint8_t *d, size_t n) { (void)from; (void)d; (void)n; }
static void vc_dump(arc_json *j) { (void)j; }
static void vc_agent(int argc, const char **argv) { (void)argc; (void)argv; printf("ARC error net voice: left out of this build (ARC_NO_MIC)\n"); }
static void vc_shutdown(void) {}
#endif
