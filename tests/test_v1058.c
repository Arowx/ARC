/* ARC 0.10.58 self-test: full-screen shaders (void screen()): the language's side and the software renderer's picture, depth and
   world lookups. Uses test_v1052.c's helpers; test_post.c compares renderers. */
static float v1058_d(int x, int y) { return y == 0 ? 1.0f : x == 0 ? 0.25f : 0.5f; }   /* the top row is sky */
static bool v1058_run(const char *body, uint8_t out[24]) {   /* 3 x 2 pixels: r = 0, 100, 200 across, g = 0, 50 down, b = 10 */
    arc_shader s = arc_shader_create("t", body); if (!s.id) return false;
    uint8_t in[24]; for (int i = 0; i < 6; i++) { in[i * 4] = (uint8_t)(i % 3 * 100); in[i * 4 + 1] = (uint8_t)(i / 3 * 50); in[i * 4 + 2] = 10; in[i * 4 + 3] = 255; }
    arc__pass P; memset(&P, 0, sizeof P); P.time = 2; P.eye = arc_v3_make(0, 0, 1); arc_m4 id = arc_m4_identity(); memcpy(P.ivp, id.m, sizeof P.ivp);   /* the world is the clip box, z -1 the nearest */
    arc__sh_screen_run(arc__sh_get(s.id), &P, in, out, 3, 2, v1058_d, NULL); arc_shader_destroy(s); return true;
}
static bool v1058_at(const uint8_t *o, int i, int r, int g, int b) { o += i * 4; bool ok = abs(o[0] - r) <= 1 && abs(o[1] - g) <= 1 && abs(o[2] - b) <= 1 && o[3] == 255; if (!ok) printf("ARC note pixel %d is %d %d %d, not %d %d %d\n", i, o[0], o[1], o[2], r, g, b); return ok; }
static void v1058_init(void) {
    uint8_t o[24];
    CHECK(v1058_run("void screen() { }", o) && v1058_at(o, 5, 200, 50, 10) && v1058_at(o, 0, 0, 0, 10));                      /* it starts as what is there */
    CHECK(v1058_run("void screen() { pixel = pixel.bgr; }", o) && v1058_at(o, 4, 10, 50, 100));
    CHECK(v1058_run("void screen() { pixel = scene(vec2(1 - uv.x, uv.y)); }", o) && v1058_at(o, 0, 200, 0, 10) && v1058_at(o, 4, 100, 50, 10));
    CHECK(v1058_run("void screen() { pixel = scene(vec2(1 / 3, 0.5)); }", o) && v1058_at(o, 2, 50, 25, 10));                    /* smoothed between four */
    CHECK(v1058_run("void screen() { pixel = scene(uv * 100 - 50); }", o) && v1058_at(o, 0, 0, 0, 10) && v1058_at(o, 5, 200, 50, 10));   /* held at the edges */
    CHECK(v1058_run("void screen() { pixel = vec3(screen_size / 10, time / 10); }", o) && v1058_at(o, 3, 77, 51, 51));
    CHECK(v1058_run("void screen() { pixel = vec3(-1, 2, 0) / vec3(1, 1, 0); }", o) && v1058_at(o, 1, 0, 255, 0));              /* cut to 0..1; what is no number is black */
    CHECK(v1058_run("void screen() { pixel = scene(vec2(0) / 0); }", o) && v1058_run("void screen() { pixel = vec3(depth(vec2(0) / 0)); }", o));   /* (nothing read outside the picture) */
    /* window depth 0.5 is z 0 here: one unit from the eye at the middle; the sky is far off, straight on */
    CHECK(v1058_run("void screen() { pixel = vec3(depth(vec2(0.5, 0.75)) / sqrt(1.25) / 2, depth(vec2(0.5, 0.1)) > 90000 ? 1 : 0, 0); }", o) && v1058_at(o, 0, 128, 255, 0));
    CHECK(v1058_run("void screen() { pixel = world_at(uv) * 0.5 + 0.5; }", o) && v1058_at(o, 3, 43, 64, 64) && v1058_at(o, 5, 213, 64, 128) && v1058_at(o, 1, 128, 191, 255));
    CHECK(v1058_run("float ring(vec2 p) { return depth(p) > 90000 ? 1 : 0; }\nvoid screen() { pixel = vec3(ring(uv)); }", o) && v1058_at(o, 1, 255, 255, 255) && v1058_at(o, 4, 0, 0, 0));   /* helpers may look too */
    /* what belongs to which */
    CHECK(sh52_err("void screen() {\n  pixel = base;\n}", 2, "'base' is for meshes")); CHECK(sh52_err("void screen() { pixel = vec3(fresnel(2)); }", 1, "is for meshes"));
    CHECK(sh52_err("void screen() { base = vec3(1); }", 1, "a mesh's: screen() changes pixel")); CHECK(sh52_err("void surface() { pixel = vec3(1); }", 1, "changed in screen()"));
    CHECK(sh52_err("vec3 f(vec2 q) { return scene(q); }\nvoid surface() { base = f(uv); }", 1, "full-screen shader's void screen()")); CHECK(sh52_err("void f() { pixel = vec3(1); }\nvoid screen() { f(); }", 1, "in screen() itself"));
    CHECK(sh52_err("void surface() { }\nvoid screen() { }", 2, "file of its own")); CHECK(sh52_err("void screen() { discard; }", 1, "discard belongs in surface()"));
    CHECK(sh52_err("blend add;\nvoid screen() { }", 1, "is for meshes")); CHECK(sh52_err("void screen() { pixel = scene(0.5); }", 1, "wants a vec2")); CHECK(sh52_err("void screen() { }\nvoid screen() { }", 2, "twice"));
    /* names that came with this stay free for a mesh shader's own use, as before */
    CHECK(sh52_is("float depth = 2; float pixel = 3; float scene = 4; r = vec3(depth, pixel, scene);", 2, 3, 4));
    { arc_shader a = arc_shader_create("own", "param float depth = 1;\nvec3 screen(vec3 a, vec3 b) { return 1 - (1 - a) * (1 - b); }\nfloat scene(vec2 q) { return q.x; }\nvoid surface() { base = screen(base, vec3(scene(uv) * depth)); }"); CHECK(a.id != 0); arc_shader_destroy(a); }
    {   /* post settings: only what can run counts, in order; depth only when asked for */
        arc_shader a = arc_shader_create("a", "void screen() { pixel = 1 - pixel; }"), b = arc_shader_create("b", "void screen() { pixel *= depth(uv); }"), m = arc_shader_create("m", "void surface() { }");
        float post[ARC__POST_COUNT] = { 0 }; uint32_t ids[ARC_POST_SHADERS]; bool dep; CHECK(arc__sh_screens(post, ids, &dep) == 0 && !dep);
        post[ARC__POST_SH0] = (float)m.id; post[ARC__POST_SH0 + 1] = (float)a.id; CHECK(arc__sh_screens(post, ids, &dep) == 1 && ids[0] == a.id && !dep);
        post[ARC__POST_SH0 + 2] = (float)b.id; CHECK(arc__sh_screens(post, ids, &dep) == 2 && ids[1] == b.id && dep);
        for (int k = 0; k < 2; k++) { char *t = arc__sh_screen_text(arc__sh_get(b.id), k); CHECK(t && strstr(t, "us_screen()") && strstr(t, k ? "ps_user" : "void main()")); free(t); }
        arc_shader_destroy(b); CHECK(arc__sh_screens(post, ids, &dep) == 1); arc_shader_destroy(a); arc_shader_destroy(m); CHECK(arc__sh_screens(post, ids, &dep) == 0);
    }
}
