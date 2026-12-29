/* ARC 0.10.89 self-test: scene files there and back, mistakes, fields, rays, bodies. (The editor: tests/scene_check.md.) Included by test_core.c */
static arc_scene *p89_parse(const char *t) { return arc_scene_parse(t, strlen(t), "t.arcscene"); }
static bool p89_bad(const char *t, const char *why) { arc_scene *s = p89_parse(t); bool ok = !s && strstr(arc_scene_error(), why) != NULL; if (!ok) printf("ARC note scene error: %s\n", arc_scene_error()); arc_scene_free(s); return ok; }
static void v1089_tick(int f) {
    if (f != 18) return;
    static const char T[] = "arcscene 1\nhour = 9.5\ntitle = \"A \\\"small\\\" hill\"\nshape \"ramp\" at=1.5,0,-3.25 turn=-12,30,0 size=4,0.5,2 tint=c8a878 type=box\nlight at=0,2.4,0 color=ffd090 range=9\n"
        "spawn \"first\" at=0,0,0 turn=90 size=1.5 team=1 note=\"over there\"\nanimals at=40,0,60 type=wolf count=3\nspawn at=-7,0.125,8\n";
    arc_scene *s = p89_parse(T); CHECK(s && arc_scene_count(s) == 5); if (!s) return;
    size_t n = 0; char *t = arc_scene_text(s, &n); CHECK(t && n == strlen(T) && !strcmp(t, T)); free(t);
    CHECK(arc_scene_get_num(s, "hour", 0) == 9.5f && !strcmp(arc_scene_get(s, "title", ""), "A \"small\" hill") && !arc_scene_get(s, "none", NULL));
    int a = arc_scene_next(s, "spawn", 0), b = arc_scene_next(s, "spawn", a + 1); CHECK(a == 2 && b == 4 && arc_scene_next(s, "spawn", b + 1) == -1 && arc_scene_find(s, "first") == 2 && arc_scene_find(s, "") == -1);
    CHECK(arc_scene_field_num(s, a, "team", 0) == 1 && !strcmp(arc_scene_field(s, a, "note", ""), "over there") && arc_scene_field_num(s, b, "team", 7) == 7 && arc_scene_at(s, a)->turn.y == 90 && arc_scene_at(s, a)->size.z == 1.5f && !arc_scene_at(s, 5));
    /* changes; an id stays when others go */
    arc_scene_item it = *arc_scene_at(s, b); int id = it.id; it.pos.x = 1.23456f; it.turn.y = 725; it.size.x = -1; arc_scene_set_item(s, b, &it); it = *arc_scene_at(s, b); CHECK(it.pos.x == 1.235f && it.turn.y == 5 && it.size.x == 0.001f && it.id == id);
    arc_scene_set_field(s, b, "team", "2"); arc_scene_set_field(s, b, "at", "9"); arc_scene_remove(s, 0); CHECK(arc_scene_count(s) == 4 && arc_scene_at(s, 3)->id == id && arc_scene_field_num(s, 3, "team", 0) == 2 && arc_scene_field_count(s, 3) == 1);
    arc_fauna_group g[4]; CHECK(arc_scene_herds(s, g, 4) == 1 && g[0].kind == ARC_ANIMAL_WOLF && g[0].count == 3 && g[0].home.z == 60);
    {   /* 0.10.91: and they live, where they were put; one that cannot live there is left out */
        arc_terrain ter = arc_terrain_create(&(arc_terrain_desc){ .samples_x = 33, .samples_z = 33, .size_x = 128, .size_z = 128, .origin = { -64, 0, -64 } }); arc_scene *z = p89_parse("arcscene 1\nanimals at=10,0,12 turn=90 type=cow\nanimals at=-20,0,8 type=rabbit count=5 range=6\nanimals at=0,0,0 type=fish\n");
        arc_fauna fa = arc_fauna_create(&(arc_fauna_desc){ .terrain = ter, .scene = z }); arc_animal one = { 0 }; CHECK(ter.id && fa.id && arc_fauna_count(fa) == 6 && arc_fauna_animal(fa, 0, &one));
        CHECK(one.kind == ARC_ANIMAL_COW && one.pos.x == 10 && one.pos.z == 12 && fabsf(one.yaw - ARC_PI / 2) < 0.001f && !arc_fauna_stale(fa)); arc_scene_set_field(z, 1, "count", "2"); CHECK(arc_fauna_stale(fa)); arc_fauna_destroy(fa);
        fa = arc_fauna_create(&(arc_fauna_desc){ .terrain = ter, .scene = z, .group = { { ARC_ANIMAL_DEER, 3 } }, .group_count = 1 }); CHECK(arc_fauna_count(fa) == 6 && !arc_fauna_stale(fa)); arc_fauna_destroy(fa); arc_scene_free(z); arc_terrain_destroy(ter);
    }
    CHECK(arc_scene_add(s, "two words", arc_v3_make(0, 0, 0)) == -1); arc_scene_free(s);
    /* mistakes: the line and why, and nothing half loaded */
    CHECK(p89_bad("", "first line")); CHECK(p89_bad("arcscene 2\n", "newer")); CHECK(p89_bad("arcscene 1\nshape at=1,2\n", "t.arcscene:2: at= needs")); CHECK(p89_bad("arcscene 1\n\n# x\nshape at=0,0,0 type\n", "t.arcscene:4: fields are"));
    CHECK(p89_bad("arcscene 1\nmodel \"gate at=1,2,3\n", "unclosed")); CHECK(p89_bad("arcscene 1\nshape size=1,2\n", "size=")); CHECK(p89_bad("arcscene 1\nshape at=nan,0,0\n", "at="));
    /* a box 4 x 0.5 x 2 turned a quarter: where rays and bodies meet it */
    s = p89_parse("arcscene 1\nshape at=10,1,0 turn=90 size=4,0.5,2\nplant at=0,0,0 type=birch\nlight at=10,5,0\n"); CHECK(s != NULL); if (!s) return;
    arc_v3 lo, hi; CHECK(arc_scene_bounds(s, 0, &lo, &hi) && fabsf(lo.x - 9) < 0.01f && fabsf(hi.x - 11) < 0.01f && fabsf(lo.y - 1) < 0.01f && fabsf(hi.y - 1.5f) < 0.01f && fabsf(hi.z - 2) < 0.01f);
    arc_hit h; CHECK(arc_scene_ray(s, arc_v3_make(10, 9, 1.8f), arc_v3_make(0, -1, 0), 50, &h) == 0 && fabsf(h.point.y - 1.5f) < 0.01f && h.user == (uint32_t)arc_scene_at(s, 0)->id); CHECK(arc_scene_ray(s, arc_v3_make(11.5f, 9, 0), arc_v3_make(0, -1, 0), 50, &h) == -1 && !h.hit);
    arc_physics w = arc_physics_create(NULL); CHECK(arc_scene_solids(s, w) == 2); arc_physics_hit ph; CHECK(arc_physics_raycast(w, arc_v3_make(10, 9, 1.8f), arc_v3_make(0, -1, 0), 50, 0, &ph) && fabsf(ph.point.y - 1.5f) < 0.01f); CHECK(arc_physics_raycast(w, arc_v3_make(-3, 1.2f, 0), arc_v3_make(1, 0, 0), 5, 0, &ph)); arc_physics_destroy(w);
    CHECK(arc_scene_mesh(s, 0).id && arc_scene_mesh(s, 1).id && !arc_scene_mesh(s, 2).id);
    /* saved, changed outside, read again in place; a broken file changes nothing */
    CHECK(arc_scene_save(s, "t1089.arcscene") && !strcmp(arc_scene_path(s), "t1089.arcscene")); arc_scene *r = arc_scene_load("t1089.arcscene"); CHECK(r && arc_scene_count(r) == 3); arc_scene_free(r);
    arc_file_write("t1089.arcscene", "arcscene 1\nspawn at=1,2,3\n", 26); CHECK(arc_scene_reload(s) && arc_scene_count(s) == 1 && arc_scene_reloaded(s) && !arc_scene_reloaded(s));
    arc_file_write("t1089.arcscene", "arcscene 1\nspawn at=1\n", 22); CHECK(!arc_scene_reload(s) && arc_scene_count(s) == 1 && !arc_scene_reloaded(s)); arc_scene_free(s); remove("t1089.arcscene"); CHECK(!arc_scene_load("t1089.arcscene") && !arc_scene_editing());
}
