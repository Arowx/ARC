/* ARC 0.10.40 self-test: several water surfaces, circles, the world mask on water (Tidepunk). The pictures and the
   frame JSON are checked in tests/water_island_check.md. Included by test_core.c (after test_v1039.c). */
static void v1040_init(void) {
    CHECK(ARC_HAS_WATERS == 1040 && ARC_MAX_WATERS == 4);
    arc_water w = arc_water_default();
    CHECK(w.radius == 0 && w.cx == 0 && w.cz == 0 && !w.no_world_mask);
    /* which surfaces cover which: the higher ones, or as high and later */
    static arc__pass p; memset(&p, 0, sizeof p); p.water = 4;
    p.wsurf[0].w[0] = 1; p.wsurf[1].w[0] = 2; p.wsurf[2].w[0] = 1; p.wsurf[3].w[0] = 0;
    p.wsurf[1].w[3] = 2; p.wsurf[1].w[4] = 7;
    float o[24];
    CHECK(arc__water_covers(&p, 1, o) == 0 && arc__water_covers(&p, 2, o) == 1 && o[0] == 7 && o[4] == 2 && o[5] == 2);
    CHECK(arc__water_covers(&p, 0, o) == 2 && arc__water_covers(&p, 3, o) == 3);
}
