/* 0.10.52: custom shaders (arc_shader.c): the language's answers and mistakes on the CPU's side; test_post.c compares renderers */
static bool sh52_run(const char *body, float out[3]) {   /* `base` after a surface() */
    arc_shader s = arc_shader_create("t", body); if (!s.id) return false;
    arc__shader_rec *S = arc__sh_get(s.id); arc__pass P; memset(&P, 0, sizeof P); P.time = 2; P.eye = arc_v3_make(0, 0, 10); float args[4] = { 1, 2, 3, 4 };
    arc__sh_point q; memset(&q, 0, sizeof q); q.uv[0] = 0.25f; q.uv[1] = 0.75f; q.world[2] = 1; q.normal[2] = 1; q.vcolor[0] = q.vcolor[1] = q.vcolor[2] = q.vcolor[3] = 1; q.tint[0] = q.tint[1] = q.tint[2] = 1; q.base[0] = 0.5f; q.base[1] = 0.25f; q.base[2] = 1;
    arc__sh_bind(S, args, &P, NULL); bool kept = arc__sh_surface(S, &q, 0); memcpy(out, q.base, sizeof(float) * 3); arc_shader_destroy(s); return kept;
}
static bool sh52_is(const char *expr, float x, float y, float z) {
    float o[3]; bool ok = sh52_run(arc_fmt("param float three = 3;\nfloat half(float x) { return x / 2; }\nfloat sum3(vec3 v) { float t = v.x; t += v.y; return t + v.z; }\nvoid surface() { vec3 r = vec3(0); %s base = r; }", expr), o);
    ok = ok && fabsf(o[0] - x) < 2e-4f && fabsf(o[1] - y) < 2e-4f && fabsf(o[2] - z) < 2e-4f;
    if (!ok) printf("ARC note shader '%s' gave %g %g %g, not %g %g %g\n", expr, (double)o[0], (double)o[1], (double)o[2], (double)x, (double)y, (double)z);
    return ok;
}
static bool sh52_err(const char *src, int line, const char *part) {   /* the mistake is reported on its line, in these words */
    arc_shader s = arc_shader_create("bad", src); const char *e = arc_shader_error((arc_shader){ 0 }); char want[32]; snprintf(want, sizeof want, "bad:%d: ", line);
    bool ok = !s.id && e && !strncmp(e, want, strlen(want)) && strstr(e, part); if (!ok) printf("ARC note shader mistake: got '%s', wanted '%s...%s'\n", e ? e : "(none)", want, part);
    arc_shader_destroy(s); return ok;
}
static void v1052_init(void) {
    /* sums, order, sizes */
    CHECK(sh52_is("r = vec3(1 + 2 * 3, (1 + 2) * 3, 7 % 4);", 7, 9, 3));
    CHECK(sh52_is("r = vec3(1 / 2, -3 % 4, 2 - 3 - 4);", 0.5f, 1, -5));
    CHECK(sh52_is("r = 2 * vec3(1, 2, 3) + 0.5;", 2.5f, 4.5f, 6.5f));
    CHECK(sh52_is("vec4 a = vec4(1, 2, 3, 4); r = a.wzy; r.zx = a.xy;", 2, 3, 1));
    CHECK(sh52_is("vec3 a = vec3(1, 2, 3); a = a.zxy; a.xy = a.yx; r = a;", 1, 3, 2));
    CHECK(sh52_is("vec2 a = vec2(1, 2); a.yx *= vec2(10, 100); a += 1; r = vec3(a, 0);", 101, 21, 0));
    CHECK(sh52_is("r = #FF8000;", 1, 128.0f / 255.0f, 0));
    CHECK(sh52_is("float x = 5; { float x = 1; r.x = x; } r.y = x;", 1, 5, 0));
    CHECK(sh52_is("r = vec3(half(half(three)), sum3(vec3(half(2), half(4), half(6))), PI);", 0.75f, 6, 3.14159265f));
    CHECK(sh52_is("r = args.xyz + vec3(uv, time);", 1.25f, 2.75f, 5));
    CHECK(sh52_is("r = view + camera_pos;", 0, 0, 11));
    /* choices and loops */
    CHECK(sh52_is("if (three > 2 && !(three > 4)) r.x = 1; else r.x = 2; r.y = three == 3 ? 5 : 6; if (three < 1) r.z = 1; else if (three < 4) r.z = 2; else r.z = 3;", 1, 5, 2));
    CHECK(sh52_is("bool b = three > 2; r = b ? vec3(1, 2, 3) : 0;", 1, 2, 3));
    CHECK(sh52_is("for (int i = 0; i < 5; i++) r.x += i; for (float k = 4; k >= 0; k -= 2) { r.y += k; for (int j = 0; j < 3; j++) r.z += 1; }", 10, 6, 9));
    CHECK(sh52_is("for (int i = 0; i < 0; i++) r.x += 1; for (int i = 3; i > 0; i--) if (i == 2) r.y = i;", 0, 2, 0));
    /* its functions */
    CHECK(sh52_is("r = vec3(sin(1), cos(1), tan(1));", 0.841471f, 0.540302f, 1.557408f));
    CHECK(sh52_is("r = vec3(atan(1, -1), atan(-1), atan(1, 0));", 2.356194f, -0.785398f, 1.570796f));
    CHECK(sh52_is("r = vec3(mod(-1, 3), fract(-0.25), sign(-2));", 2, 0.75f, -1));
    CHECK(sh52_is("r = vec3(pow(2, 3), sqrt(-1), exp2(3));", 8, 0, 8));
    CHECK(sh52_is("r = vec3(clamp(5, 0, 2), mix(2, 4, 0.25), smoothstep(0, 2, 1));", 2, 2.5f, 0.5f));
    CHECK(sh52_is("r = vec3(length(vec2(3, 4)), distance(vec3(1), vec3(1, 1, 3)), dot(vec3(1, 2, 3), vec3(4, 5, 6)));", 5, 2, 32));
    CHECK(sh52_is("r = cross(vec3(1, 0, 0), vec3(0, 1, 0)) + reflect(vec3(1, -1, 0), vec3(0, 1, 0));", 1, 1, 1));
    CHECK(sh52_is("r = normalize(vec3(0)) + normalize(vec3(0, 3, 4));", 0, 0.6f, 0.8f));
    CHECK(sh52_is("r = hsv(vec3(1 / 3, 1, 1)) + vec3(luma(vec3(1)), 0, fresnel(3));", 1, 1, 0));
    CHECK(sh52_is("r = vec3(rotate(vec2(1, 0), PI / 2), step(2, 1));", 0, 1, 0));
    CHECK(sh52_is("r = vec3(max(1, 2), min(vec2(1, 5), 3).y, round(2.5));", 2, 3, 3));
    {   /* noise: in range, steady, not flat */
        float a[3], b[3], lo = 9, hi = -9; for (int i = 0; i < 40; i++) { CHECK(sh52_run(arc_fmt("void surface() { base = vec3(noise(vec2(%g, 1.5)), fbm(vec3(%g, 0, 2)), hash(%d)); }", i * 0.37, i * 0.61, i), a)); for (int k = 0; k < 3; k++) { if (a[k] < lo) lo = a[k]; if (a[k] > hi) hi = a[k]; } }
        CHECK(lo >= 0 && hi <= 1 && hi - lo > 0.6f);
        CHECK(sh52_run("void surface() { base = vec3(noise(vec3(-7.3, 2.2, 0.4))); }", a) && sh52_run("void surface() { base = vec3(noise(vec3(-7.3, 2.2, 0.4))); }", b) && a[0] == b[0]);
    }
    {   /* what is not a number never reaches the picture; discard; many copies of a name */
        float a[3]; CHECK(sh52_run("void surface() { base = vec3(1 / uv.x * 0) / (uv.x - uv.x); }", a) && a[0] == 0);
        CHECK(!sh52_run("void surface() { if (uv.y > 0.5) discard; base = vec3(1); }", a)); CHECK(sh52_run("void surface() { if (uv.y < 0.5) discard; }", a) && a[0] == 0.5f);
        CHECK(sh52_run("void surface() { base = vec3(3); if (uv.x < 0.5) return; base = vec3(4); }", a) && a[0] == 3);
    }
    /* mistakes: the line and what it is about */
    CHECK(sh52_err("void surface() {\n  base = colour;\n}", 2, "'colour' is not declared"));
    CHECK(sh52_err("void surface() {\n\n  vec2 a = vec3(1);\n}", 3, "'a' is a vec2"));
    CHECK(sh52_err("void surface() { base = vec2(1) + vec3(1); }", 1, "sizes differ"));
    CHECK(sh52_err("void surface() { base = vec3(1, 2); }", 1, "2 numbers"));
    CHECK(sh52_err("vec2 twice(bool p) { p *= 2; return vec2(1.0, 2.0); }", 1, "not a bool"));   /* 0.10.97 */
    CHECK(sh52_is("bool b = three > 2; b = !b; bool c = b; r = b || c ? vec3(1, 2, 3) : 4;", 4, 4, 4));
    CHECK(sh52_err("void surface() { base.x = 1 }", 1, "expected ';'"));
    CHECK(sh52_err("void surface() { if (uv.x) base.x = 1; }", 1, "comparison"));
    CHECK(sh52_err("void surface() { while (true) { } }", 1, "no while"));
    CHECK(sh52_err("void surface() { for (int i = 0; i < 1000; i++) base.x += 1; }", 1, "too many rounds"));
    CHECK(sh52_err("void surface() { for (int i = 0; i < uv.x; i++) base.x += 1; }", 1, "constant"));
    CHECK(sh52_err("param float s = 1;\nvoid surface() { s = 2; }", 2, "the game sets it"));
    CHECK(sh52_err("void surface() { uv.x = 1; }", 1, "cannot be changed"));
    CHECK(sh52_err("float f(float x) { return f(x); }\nvoid surface() { }", 1, "no function 'f'"));
    CHECK(sh52_err("float f(float x) { x += 1; }\nvoid surface() { }", 1, "return"));
    CHECK(sh52_err("void f() { base = vec3(1); }\nvoid surface() { f(); }", 1, "only be changed in surface()"));
    CHECK(sh52_err("void vertex() { base = vec3(1); }", 1, "changed in surface()"));
    CHECK(sh52_err("texture t;\nvoid vertex() { position += tex(t, uv).rgb; }", 2, "surface() only"));
    CHECK(sh52_err("void surface() { base = tex(t, uv).rgb; }", 1, "texture NAME"));
    CHECK(sh52_err("param float base = 1;\nvoid surface() { }", 1, "ARC's own names"));
    CHECK(sh52_err("#version 300 es\nvoid surface() { }", 1, "preprocessor"));
    CHECK(sh52_err("void surface() { float a__b = 1; }", 1, "names do not"));
    CHECK(sh52_err("void surface() { base = vec3(1);", 1, "'}' is missing"));
    CHECK(sh52_err("param float a = 1;", 1, "no void surface()"));
    CHECK(sh52_err("const float a = 1 / 0;\nvoid surface() { }", 1, "finite"));
    CHECK(sh52_err("", 1, "no void surface()"));
    {   /* params: defaults, setting, a reload keeps what the game set; texture slots; the text for the graphics card */
        arc_shader s = arc_shader_create("p", "param float speed = 1.5;\nparam color c = #FF0000;\nparam vec2 v = vec2(1, 2);\ntexture a;\nblend add;\nvoid vertex() { position.y += speed; }\nvoid surface() { base = c * v.x; metallic = 1; }");
        CHECK(s.id && !arc_shader_error(s)); arc__shader_rec *S = arc__sh_get(s.id);
        CHECK(S && S->nparam == 3 && S->param[0].v[0] == 1.5f && S->param[1].v[0] == 1 && S->param[2].v[1] == 2 && S->ntex == 1 && S->blend == ARC__MB_ADD && S->pbr && S->has_vertex && S->has_surface);
        CHECK(arc_shader_set(s, "speed", 4) && arc_shader_set_color(s, "c", 0x0000FF) && arc_shader_set_vec(s, "v", 5, 6, 7, 8) && !arc_shader_set(s, "nothing", 1) && !arc_shader_set_texture(s, "b", (arc_texture){ 1 }));
        CHECK(S->param[0].v[0] == 4 && S->param[1].v[0] == 0 && S->param[1].v[2] == 1 && S->param[2].v[1] == 6 && S->param[2].v[2] == 0);
        int ver = S->ver; char e[256]; CHECK(!arc__sh_compile(S, "void surface() { oops; }", e, sizeof e) && S->ver == ver && S->nparam == 3);   /* a mistake leaves the old one whole */
        CHECK(arc__sh_compile(S, "param float speed = 1;\nparam float extra = 9;\nvoid surface() { base = vec3(speed); }", e, sizeof e) && S->ver > ver && S->nparam == 2 && S->param[0].v[0] == 4 && S->param[1].v[0] == 9 && !S->blend && !S->pbr);
        for (int k = 0; k < 3; k++) { char *t = arc__sh_text(S, k, k == 2); CHECK(t && (strstr(t, "us_surface") != NULL) == (k > 0) && (strstr(t, "u_us[0].x")!= NULL) == (k > 0)); free(t); }
        arc_mesh m = arc_mesh_cube(0xFFFFFF); arc_mesh_set_shader(m, s); CHECK(arc__meshes[m.id].shader == s.id); arc_shader_destroy(s); CHECK(!arc__meshes[m.id].shader && !arc__sh_get(s.id)); arc_mesh_destroy(m);
        CHECK(!arc_shader_load("no/such.arcshader").id);
        const char *p = arc_file_exists("../tests/shaders/everything.arcshader") ? "../tests/shaders/everything.arcshader" : "tests/shaders/everything.arcshader";
        if (arc_file_exists(p)) { arc_shader a = arc_shader_load(p); CHECK(a.id && !arc_shader_error(a)); arc_shader_destroy(a); }   /* every word of the language, in one file */
    }
}
