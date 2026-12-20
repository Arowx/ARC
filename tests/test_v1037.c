/* ARC 0.10.37 self-test: arc_draw_water's defaults and calls outside a frame (Tidepunk). The look on every renderer
   is checked in tests/water_check.md and tests/water_island_check.md. Included by test_core.c (after test_v1036.c). */
static void v1037_init(void) {
    CHECK(ARC_HAS_WATER == 1037);
    arc_water w = arc_water_default();
    CHECK(w.level == 0 && w.shallow_rgb == 0x6CD9C4 && w.deep_rgb == 0x1F6E85 && feq(w.deep, 2.0f) && feq(w.clarity, 0.8f));
    CHECK(w.foam_rgb == 0xF4FBFA && feq(w.foam_width, 0.4f) && feq(w.foam_amount, 1.0f));
    CHECK(feq(w.wave_scale, 0.35f) && feq(w.wave_speed, 0.6f) && feq(w.wave_strength, 0.35f) && feq(w.reflect, 0.5f) && feq(w.caustics, 0.6f));
    CHECK(w.x0 == 0 && w.z0 == 0 && w.x1 == 0 && w.z1 == 0 && w.normal_map.id == 0);
    arc_draw_water(NULL);   /* no water, nothing happens */
    arc_draw_water(&w);     /* outside a frame: ignored */
}
