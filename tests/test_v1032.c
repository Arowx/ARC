/* ARC 0.10.32 self-test: private messages and secret dealing (Traitors #30), in the shared session core. The sessions
   (4 players on a relay: cards, whispers, a valid and a forged reveal, a rejoin; 3 on a LAN; an old relay refusing) are
   run by hand with netturns_headless. Included by test_core.c (after test_v085_relay.c). */
static uint64_t v1032_rnd_state;
static uint64_t v1032_rnd(void) { v1032_rnd_state = v1032_rnd_state * 6364136223846793005ull + 1442695040888963407ull; return v1032_rnd_state >> 11; }
static void v1032_init(void) {
    CHECK(ARC_HAS_NET_PRIVATE == 1032);
    net_view v; memset(&v, 0, sizeof v); v.owner = -1;
    for (int p = 0; p < 4; p++) view_apply(&v, NK_JOIN, p, "x");
    static char cards[4][NCORE_CARD_MAX + 1] = { "traitor", "seer", "doctor", "villager" };
    static char card_of[NCORE_MAXP][NCORE_CARD_MAX + 1], salt_of[NCORE_MAXP][33]; char text[1024];
    CHECK(!ncore_deal(&v, cards, 4, v1032_rnd, card_of, salt_of, text, sizeof text));      /* not started */
    view_apply(&v, NK_START, 0, "7 simultaneous");
    CHECK(!ncore_deal(&v, cards, 3, v1032_rnd, card_of, salt_of, text, sizeof text));      /* fewer cards than players */
    unsigned fl = 0; CHECK(ncore_cmd_check(&v, 1, NK_REVEAL, &fl, false) != NULL);         /* nothing dealt yet */
    v1032_rnd_state = 99;
    CHECK(ncore_deal(&v, cards, 4, v1032_rnd, card_of, salt_of, text, sizeof text));
    int seen[4] = { 0 };   /* every card dealt once */
    for (int p = 0; p < 4; p++) for (int k = 0; k < 4; k++) if (!strcmp(card_of[p], cards[k])) seen[k]++;
    CHECK(seen[0] == 1 && seen[1] == 1 && seen[2] == 1 && seen[3] == 1);
    CHECK(strlen(salt_of[0]) == 32 && strcmp(salt_of[0], salt_of[1]) != 0);
    CHECK(strstr(text, cards[0]) == NULL && strstr(text, "seer") == NULL);   /* the public text names no card */
    view_apply(&v, NK_DEAL, 0, text);
    CHECK(v.dealt && strlen(v.commit[0]) == 40 && strlen(v.commit[3]) == 40 && !v.commit[4][0]);
    /* a true reveal, a forged one (another card with my salt), and no second reveal */
    char t[80];
    snprintf(t, sizeof t, "%s %s", salt_of[2], card_of[2]); view_apply(&v, NK_REVEAL, 2, t);
    CHECK(v.rev[2].state == 1 && !strcmp(v.rev[2].card, card_of[2]));
    snprintf(t, sizeof t, "%s %s", salt_of[1], !strcmp(card_of[1], "traitor") ? "seer" : "traitor"); view_apply(&v, NK_REVEAL, 1, t);
    CHECK(v.rev[1].state == 2);
    fl = 0; CHECK(ncore_cmd_check(&v, 2, NK_REVEAL, &fl, false) != NULL);   /* revealed already */
    fl = 0; CHECK(ncore_cmd_check(&v, 3, NK_REVEAL, &fl, false) == NULL && (fl & NCORE_FREE));
    CHECK(ncore_cmd_check(&v, 3, NK_DEAL, &fl, true) != NULL);              /* a deal is never a player's command */
    /* a new deal replaces the commitments and forgets the reveals */
    v1032_rnd_state = 5; CHECK(ncore_deal(&v, cards, 4, v1032_rnd, card_of, salt_of, text, sizeof text));
    view_apply(&v, NK_DEAL, 0, text); CHECK(v.rev[2].state == 0 && v.rev[1].state == 0);
    /* the private log: ids grow, long texts are cut at 1024 bytes, the oldest go past NCORE_PRIV_KEEP */
    ncore_privlog L; memset(&L, 0, sizeof L);
    static char big[2000]; memset(big, 'x', sizeof big - 1);
    ncore_priv *e = ncore_priv_add(&L, NCORE_PRIV_WHISPER, 1, 3, big); CHECK(e && e->id == 1 && strlen(e->text) == NCORE_WHISPER_MAX);
    for (int i = 0; i < NCORE_PRIV_KEEP + 5; i++) ncore_priv_add(&L, NCORE_PRIV_WHISPER, 0, 4, "hi");
    CHECK(L.n == NCORE_PRIV_KEEP && L.it[L.n - 1].id == (uint32_t)NCORE_PRIV_KEEP + 6 && L.it[0].id == 7);
    ncore_priv_free(&L); CHECK(L.n == 0);
    CHECK(!arc_net_private_supported() && !arc_net_whisper(1, "x") && !arc_net_deal((const char *const[]){ "a" }, 1) && !arc_net_reveal());   /* offline */
}
