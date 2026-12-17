/* ARC 0.10.31 self-test: 16 players in turn-based sessions (Traitors #29), checked in the shared session core
   (src/arc_net_core.h, also the relay's). The sessions themselves (12 and 16 players on one relay, a 17th refused,
   10 on a LAN) are run by hand with netturns_headless. Included by test_core.c (after test_v085_relay.c). */
static void v1031_init(void) {
    CHECK(ARC_NET_MAX_PLAYERS == 16 && NCORE_MAXP == 16 && NET_PROTO == 2 && ARC_HAS_NET_16_PLAYERS == 1031);
    CHECK(ARC_NET_ROLLBACK_PLAYERS == 4);   /* (real-time rollback keeps its own cap) */
    /* simultaneous turns with 14 players: the turn ends only when the last of them (player 13) has ended it */
    net_view v; memset(&v, 0, sizeof v); v.owner = -1;
    for (int p = 0; p < 14; p++) view_apply(&v, NK_JOIN, p, "x");
    view_apply(&v, NK_START, 0, "42 simultaneous");
    CHECK(v.started && v.simul && v.turn == 1);
    for (int p = 0; p < 13; p++) CHECK(view_apply(&v, NK_TURN, p, "") == NCORE_TURN_DONE);
    CHECK(ncore_turn_pending(&v) == (1u << 13) && v.turn == 1);
    unsigned fl = 0; CHECK(ncore_cmd_check(&v, 12, NK_TURN, &fl, false) != NULL);   /* ended already */
    CHECK(ncore_cmd_check(&v, 13, NK_TURN, &fl, false) == NULL);
    CHECK(view_apply(&v, NK_TURN, 13, "") == (NCORE_TURN_DONE | NCORE_TURN_ADVANCED) && v.turn == 2 && v.done == 0);
    /* a player past 8 leaving lets the turn end without them */
    for (int p = 0; p < 13; p++) view_apply(&v, NK_TURN, p, "");
    CHECK(v.turn == 2 && ncore_turn_pending(&v) == (1u << 13));
    view_apply(&v, NK_LEAVE, 13, ""); CHECK(v.turn == 3);
    /* desync rows: hashes from players 0..15, a mismatch only from player 15 is caught */
    static net_hrow ring[8]; memset(ring, 0, sizeof ring);
    for (int p = 0; p < 15; p++) CHECK(!ncore_hash_put(ring, 8, 5, p, 0x1234, -1));
    CHECK(ncore_hash_put(ring, 8, 5, 15, 0x9999, -1));
    CHECK(ring[5].have == 0xFFFF);
}
