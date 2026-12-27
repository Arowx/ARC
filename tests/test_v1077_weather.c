/* ARC 0.10.77 self-test: weather. The ground over time, lightning, the same on every run, wet and white floors, dry boxes, dry meshes, drops.
   Included by test_core.c. */
static void t77_run(arc_weather *w, float seconds) { for (int i = (int)(seconds / arc_dt()); i > 0; i--) arc_weather_tick(w); }
/* a grey floor filling the view from above; returns its middle pixel (r + g * 256 + b * 65536) */
static uint32_t t77_floor(const arc_weather *w, arc_mesh m, float wet, float snow) {
    int W, H; arc__gfx_begin(); arc_camera c = { { 0.3f, 5, 0.2f }, { 0.3f, 0, 0.2f }, { 0, 0, 1 }, 0.6f, 0, 0.1f, 100 }; arc_set_camera(&c); arc_set_light(arc_v3_make(0.2f, 1, 0), 0x909090, 0x404040);
    if (!w && wet >= 0) arc_set_wet_snow(wet, snow);
    arc_mesh_style st = { .tint = 0x808080 }; arc_draw_mesh_styled(m, arc_m4_scale(arc_v3_make(40, 0.02f, 40)), &st);
    if (w) arc_weather_draw(w, NULL);
    arc__gfx_end(true); uint8_t *p = arc__gfx_read_frame(&W, &H); if (!p) return 0; const uint8_t *q = p + ((size_t)(H / 2) * (size_t)W + (size_t)(W / 2)) * 4; uint32_t v = q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16; free(p); return v;
}
static void v1077_tick(int f) {
    if (f != 18) return;
    arc_weather w; memset(&w, 0, sizeof w); w.volume = -1;
    /* changes: half way, then there */
    arc_weather_change(&w, ARC_WEATHER_RAIN, 0); CHECK(w.now.rain > 0.6f && w.left == 0); arc_weather_change(&w, ARC_WEATHER_SNOW, 4); t77_run(&w, 2); CHECK(w.now.rain > 0.2f && w.now.rain < 0.45f && w.now.snow > 0.2f); t77_run(&w, 2.1f);
    { arc_weather_look s = arc_weather_preset(ARC_WEATHER_SNOW); CHECK(!memcmp(&w.now, &s, sizeof s)); s = arc_weather_preset((arc_weather_kind)99); CHECK(s.rain == 0); }
    arc_weather_change(NULL, ARC_WEATHER_RAIN, 1); arc_weather_tick(NULL); arc_weather_draw(NULL, NULL); CHECK(arc_weather_flash(NULL) == 0);
    /* the ground: wet in half a minute, dry in two, white in a few, melted by rain */
    memset(&w, 0, sizeof w); w.volume = -1; arc_weather_change(&w, ARC_WEATHER_RAIN, 0); t77_run(&w, 5); CHECK(w.wet > 0.1f && w.wet < 0.4f); t77_run(&w, 30); CHECK(w.wet == 1); arc_weather_change(&w, ARC_WEATHER_CLEAR, 0); t77_run(&w, 40); CHECK(w.wet > 0.4f && w.wet < 0.7f); t77_run(&w, 60); CHECK(w.wet == 0);
    arc_weather_change(&w, ARC_WEATHER_SNOW, 0); t77_run(&w, 95); CHECK(w.white == 1 && w.wet == 0); arc_weather_change(&w, ARC_WEATHER_CLEAR, 0); t77_run(&w, 20); CHECK(w.white < 0.9f && w.wet > 0.1f); t77_run(&w, 200); CHECK(w.white == 0 && w.wet == 0);
    w.speed = 10; arc_weather_change(&w, ARC_WEATHER_SNOW, 0); t77_run(&w, 10); CHECK(w.white == 1);
    /* lightning: some, none at once, thunder after it, and the same twice */
    arc_weather a, b; memset(&a, 0, sizeof a); a.volume = -1; arc_weather_change(&a, ARC_WEATHER_STORM, 0); b = a; arc_weather_tick(&a); arc_weather_tick(&b); CHECK(a.strikes == 0);
    float top = 0; for (int i = 0; i < (int)(120 / arc_dt()); i++) { arc_weather_tick(&a); top = arc_maxf(top, arc_weather_flash(&a)); CHECK(a.thunders <= a.strikes); }
    t77_run(&b, 120); CHECK(!memcmp(&a, &b, sizeof a)); CHECK(a.strikes >= 7 && a.strikes <= 25 && a.thunders >= a.strikes - 1 && top > 0.8f); a.strike_age = 0; CHECK(arc_weather_flash(&a) > 0.8f); a.flash = -1; CHECK(arc_weather_flash(&a) == 0);
    /* on the screen */
    arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_fog(0, 0, 0); arc_mesh m = arc_mesh_cube(0xFFFFFF);
    uint32_t dry = t77_floor(NULL, m, 0, 0), wet = t77_floor(NULL, m, 0.35f, 0), white = t77_floor(NULL, m, 0, 1); CHECK((dry & 255) > 40 && (wet & 255) < (dry & 255) * 0.95f && (white & 255) > (dry & 255) * 1.4f && (white >> 16) > (white & 255));
    arc_mesh_set_weather(m, false); CHECK(t77_floor(NULL, m, 1, 0) == dry && t77_floor(NULL, m, 0, 1) == dry); arc_mesh_set_weather(m, true); CHECK(t77_floor(NULL, m, 0, 1) == white);
    memset(&w, 0, sizeof w); w.volume = -1; w.white = 1; CHECK(t77_floor(&w, m, 0, 0) == white);   /* (the draw's look holds for meshes drawn before it) */
    w.dry_count = 1; w.dry[0] = (arc_weather_box){ { -3, -1, -3 }, { 3, 3, 3 } }; CHECK(t77_floor(&w, m, 0, 0) == dry); w.dry[0].lo.x = 1.5f; CHECK(t77_floor(&w, m, 0, 0) == white);
    w.dry_count = 0; w.water = true; w.water_y = 1; CHECK(t77_floor(&w, m, 0, 0) == dry); w.water = false;
    /* drops: more in heavier rain, a limit, none where it is dry, none without rain */
    w.white = 0; w.time = 3; w.now = arc_weather_preset(ARC_WEATHER_CLEAR); t77_floor(&w, m, 0, 0); CHECK(arc__wx_drops == 0 && arc__wx_rings == 0);
    w.now = arc_weather_preset(ARC_WEATHER_DRIZZLE); t77_floor(&w, m, 0, 0); int few = arc__wx_drops; w.now = arc_weather_preset(ARC_WEATHER_STORM); t77_floor(&w, m, 0, 0); CHECK(few > 50 && arc__wx_drops > few * 2 && arc__wx_drops < 2500 && arc__wx_rings > 0);
    w.max_drops = 100; t77_floor(&w, m, 0, 0); CHECK(arc__wx_drops > 5 && arc__wx_drops <= 100); w.max_drops = 0; w.dry_count = 1; w.dry[0] = (arc_weather_box){ { -50, -50, -50 }, { 50, 50, 50 } }; t77_floor(&w, m, 0, 0); CHECK(arc__wx_drops == 0 && arc__wx_rings == 0); w.dry_count = 0;
    w.now = arc_weather_preset(ARC_WEATHER_BLIZZARD); t77_floor(&w, m, 0, 0); CHECK(arc__wx_drops > 500 && arc__wx_rings == 0);
    /* a scene that stops drawing its weather is dry again */
    w.now = arc_weather_preset(ARC_WEATHER_CLEAR); w.white = 1; CHECK(t77_floor(&w, m, 0, 0) == white);
    t77_floor(NULL, m, -1, 0); CHECK(t77_floor(NULL, m, -1, 0) == dry);
    arc_set_wet_snow(0, 0);
}
