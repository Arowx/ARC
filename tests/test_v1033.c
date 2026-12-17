/* ARC 0.10.33 self-test: fellow holders and commands sent as a card (Traitors #33), in the shared session core. The
   sessions (4 players on a relay, one and two traitors, a rejoin; a LAN pair) are run by hand with netturns_headless.
   Included by test_core.c (after test_v085_relay.c). */
static void v1033_init(void) {
    CHECK(ARC_HAS_NET_CARDS == 1033 && ARC_NET_FROM_CARD == NCORE_FROM_CARD && ARC_NET_FROM_CARD != ARC_NET_EVERYONE);
    /* the card command's text survives a message (control characters become spaces), cards with spaces included */
    char t[256], card[NCORE_CARD_MAX + 1];
    ncore_card_text(t, sizeof t, "the traitor", "pick 5");
    CHECK(!strcmp(t, "11:the traitor pick 5"));
    const char *cmd = ncore_card_split(t, card); CHECK(cmd && !strcmp(card, "the traitor") && !strcmp(cmd, "pick 5"));
    CHECK(!ncore_card_split("x:traitor pick", card) && !ncore_card_split("40:traitor pick", card) && !ncore_card_split("7:traitorpick", card));
    /* fellows: only for "known" cards, never yourself */
    static char held[NCORE_MAXP][NCORE_CARD_MAX + 1] = { "traitor", "faithful", "traitor", "faithful", "traitor" };
    static char known[1][NCORE_CARD_MAX + 1] = { "traitor" };
    CHECK(ncore_fellows(held, 0, known, 1) == ((1u << 2) | (1u << 4)));
    CHECK(ncore_fellows(held, 4, known, 1) == ((1u << 0) | (1u << 2)));
    CHECK(ncore_fellows(held, 1, known, 1) == 0 && ncore_fellows(held, 7, known, 1) == 0);
    CHECK(ncore_fellows_named("traitor", known, 1) && !ncore_fellows_named("faithful", known, 1));
    /* who may send as a card: in the match, after a deal, holding it; and it changes nothing in the view */
    net_view v; memset(&v, 0, sizeof v); v.owner = -1;
    for (int p = 0; p < 5; p++) view_apply(&v, NK_JOIN, p, "x");
    CHECK(ncore_card_check(&v, 0, held, "traitor") != NULL);           /* not started */
    view_apply(&v, NK_START, 0, "3 simultaneous");
    CHECK(ncore_card_check(&v, 0, held, "traitor") != NULL);           /* no deal yet */
    v.dealt = true;
    CHECK(ncore_card_check(&v, 0, held, "traitor") == NULL && ncore_card_check(&v, 1, held, "traitor") != NULL);
    CHECK(ncore_card_check(&v, 9, held, "traitor") != NULL);           /* nobody there */
    for (int p = 0; p < 5; p++) view_apply(&v, NK_TURN, p, "");         /* turn 1 ends: a card command is still fine */
    CHECK(v.turn == 2 && ncore_card_check(&v, 2, held, "traitor") == NULL);
    net_view before = v; CHECK(view_apply(&v, NK_CARD, NCORE_FROM_CARD, "7:traitor pick 3") == 0);
    CHECK(!memcmp(&before, &v, sizeof v));
    CHECK(!arc_net_command_as_card("traitor", "pick 1") && arc_net_fellows() == 0 && arc_net_command_card() == NULL);   /* offline */
}
