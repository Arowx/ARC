/* ARC sample (0.10.89): scenes and the scene editor. A ball to roll (WASD or the arrows, SPACE jumps) through things placed by hand: collect the coins, then reach the gate.
   F2 stops the game: put ramps, trees, lamps, coins where you like, F2 again plays on in it. The ball is the game's own: the editor lists it too, to move it when it is stuck; R puts it back at the start. CTRL+S keeps it (assets/scenes/hill.arcscene, a small text file).
   Commands: `scene ...` (`scene` alone lists them), `tp X Z`, `roll X Z SECONDS`, `restart`. */
#include "../../include/arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COINS 128
static arc_scene *scene; static arc_terrain land; static arc_flora grass; static arc_fauna herds; static arc_physics world; static arc_mesh ball_mesh, coin_mesh; static arc_v3 *tris; static int ntris;
static int ball, coins, got, falls; static bool taken[COINS], won; static float yaw = 0, spin, push_x, push_z, push_t; static arc_v3 was, look_at, look_was;
static arc_day day = { .clouds = 0.35f, .ambient = 1.2f, .fog = 0.0012f };

static arc_v3 start_at(void) { int i = arc_scene_next(scene, "start", 0); arc_v3 p = i >= 0 ? arc_scene_at(scene, i)->pos : arc_v3_make(0, arc_terrain_height(land, 0, 0), 0); p.y += 0.6f; return p; }
static arc_v3 ball_pos(void) { return arc_physics_pos(world, ball); }
static void build(void *user) {   /* the physics from the scene as it is now; the ball stays where it is (the editor calls this after each change) */
    (void)user; arc_v3 p = world.id ? ball_pos() : start_at(); if (world.id) arc_physics_destroy(world);
    world = arc_physics_create(NULL); arc_physics_add_triangles(world, tris, ntris * 3); arc_scene_solids(scene, world);
    ball = arc_physics_add(world, &(arc_body_desc){ .shape = ARC_SHAPE_SPHERE, .size = { 0.45f, 0, 0 }, .pos = p, .mass = 8, .friction = 1.2f, .restitution = 0.25f, .angular_damping = 0.4f });
    if (!herds.id || arc_fauna_stale(herds)) { arc_fauna_destroy(herds); herds = arc_fauna_create(&(arc_fauna_desc){ .terrain = land, .flora = grass, .seed = 3, .scene = scene }); }   /* the animals placed in it, alive */
    day.hour = arc_scene_get_num(scene, "hour", 9.5f); coins = 0; for (int i = -1; (i = arc_scene_next(scene, "coin", i + 1)) >= 0; ) coins++;
}
static void restart(void) { memset(taken, 0, sizeof taken); got = falls = 0; won = false; arc_physics_destroy(world); world.id = 0; build(NULL); was = look_at = look_was = ball_pos(); }

static arc_v3 ball_where(void *user) { (void)user; return ball_pos(); }
static void ball_put(arc_v3 p, void *user) { (void)user; arc_physics_set_pos(world, ball, p, (arc_quat){ 0, 0, 0, 1 }); arc_physics_set_vel(world, ball, arc_v3_make(0, 0, 0), arc_v3_make(0, 0, 0)); was = look_at = look_was = p; push_t = 0; }

static void init(void) {
    static const char *const DIR[3] = { "assets", "samples/scene/assets", "../samples/scene/assets" };   /* its own folder, ARC's, ARC's build folder */
    const char *name = arc_arg_value("scene-name");   /* another scene there than hill: tests/scene_check.md plays `check`, so that hill is yours to change */
    static char AT[3][160]; for (int i = 0; i < 3; i++) snprintf(AT[i], sizeof AT[i], "%s/scenes/%s.arcscene", DIR[i], name ? name : "hill");
    const char *path = AT[0]; for (int i = 0; i < 3 && !scene; i++) if (arc_file_exists(AT[i])) { path = AT[i]; scene = arc_scene_load(path); if (!scene) printf("ARC error %s\n", arc_scene_error()); }
    if (!scene) scene = arc_scene_new();
    land = arc_land_create(&(arc_land_desc){ .kind = ARC_LAND_HILLS, .seed = 3, .size = 160, .samples = 65, .height = 9, .flat = { { 0, 9, 1 } }, .flat_count = 1 });
    grass = arc_flora_create(land, &(arc_flora_desc){ .kind = ARC_FLORA_MEADOW, .seed = 3, .trees = -1, .bushes = 0.4f });
    tris = (arc_v3 *)malloc(sizeof(arc_v3) * 3 * 8192); ntris = arc_terrain_triangles(land, tris, 8192 * 3) / 3;
    ball_mesh = arc_mesh_sphere(0xE8E4D8, 24); coin_mesh = arc_mesh_cylinder(0xFFC830, 20);
    static const arc_editor_field coin[] = { { .name = "worth", .type = ARC_FIELD_INT, .min = 1, .max = 5 } }, settings[] = { { .name = "hour", .type = ARC_FIELD_NUM, .min = 0, .max = 24, .step = 0.25f, .def = "9.5" } };
    static const arc_scene_kind kinds[] = { { .kind = "start", .rgb = 0x60FF80 }, { .kind = "coin", .rgb = 0xFFC830, .fields = coin, .field_count = 1 }, { .kind = "goal", .rgb = 0x60C0FF } };
    static const arc_scene_live live[] = { { "ball", 0.45f, ball_where, ball_put } };
    arc_scene_edit(&(arc_scene_edit_desc){ .scene = scene, .path = path, .models = path == AT[0] ? "assets" : path == AT[1] ? "samples/scene/assets" : "../samples/scene/assets", .terrain = land, .kinds = kinds, .kind_count = 3, .settings = settings, .setting_count = 1, .changed = build, .live = live, .live_count = 1 });
    build(NULL); restart();
}
static void tick(void) {
    float dt = arc_dt(); if (arc_scene_reloaded(scene)) build(NULL);
    float x = (float)(arc_key_down(ARC_KEY_D) || arc_key_down(ARC_KEY_RIGHT)) - (float)(arc_key_down(ARC_KEY_A) || arc_key_down(ARC_KEY_LEFT)), z = (float)(arc_key_down(ARC_KEY_W) || arc_key_down(ARC_KEY_UP)) - (float)(arc_key_down(ARC_KEY_S) || arc_key_down(ARC_KEY_DOWN));
    if (push_t > 0) { push_t -= dt; x = push_x; z = push_z; }
    arc_v3 p = ball_pos(), f = arc_v3_make((arc_sinf(yaw) * z - arc_cosf(yaw) * x) * 95, 0, (arc_cosf(yaw) * z + arc_sinf(yaw) * x) * 95), v = arc_physics_vel(world, ball);
    if (x != 0 || z != 0) arc_physics_impulse(world, ball, arc_v3_scale(f, dt * (v.x * f.x + v.z * f.z > 9 * 95 ? 0.1f : 1)), p);
    if (arc_key_pressed(ARC_KEY_SPACE)) { if (arc_physics_raycast(world, arc_v3_make(p.x, p.y - 0.46f, p.z), arc_v3_make(0, -1, 0), 0.2f, 0, NULL)) arc_physics_impulse(world, ball, arc_v3_make(0, 44, 0), p); }
    was = p; arc_physics_step(world, dt); p = ball_pos(); look_was = look_at; look_at = arc_v3_lerp(look_at, p, arc_minf(1, dt * 7)); spin += dt * 2.4f; arc_fauna_scare(herds, p, -0.6f); arc_fauna_tick(herds, NULL);
    if (p.y < -20 || arc_key_pressed(ARC_KEY_R)) { falls++; ball_put(start_at(), NULL); }
    for (int i = -1, k = 0; (i = arc_scene_next(scene, "coin", i + 1)) >= 0 && k < COINS; k++) if (!taken[k] && arc_v3_dist(arc_v3_add(arc_scene_at(scene, i)->pos, arc_v3_make(0, 0.6f, 0)), p) < 1.1f) { taken[k] = true; got += (int)arc_scene_field_num(scene, i, "worth", 1); }
    int g = arc_scene_next(scene, "goal", 0), left = 0; for (int k = 0; k < coins && k < COINS; k++) left += !taken[k]; if (g >= 0 && !left && arc_v3_dist(arc_scene_at(scene, g)->pos, p) < 2) won = true;
}
static void draw(float alpha) {
    arc_v3 p = arc_v3_lerp(was, ball_pos(), alpha), at = arc_v3_lerp(look_was, look_at, alpha), eye = arc_v3_make(at.x - arc_sinf(yaw) * 11, at.y + 6, at.z - arc_cosf(yaw) * 11); eye.y = arc_maxf(eye.y, arc_terrain_height(land, eye.x, eye.z) + 1.5f);
    arc_camera cam = { eye, arc_v3_add(at, arc_v3_make(0, 1, 0)), { 0, 1, 0 }, 1.0f, 0, 0.1f, 900 }; arc_set_camera(&cam);
    arc_set_day(&day); arc_set_shadow_cascades(3, 90); arc_set_shadows(p, 50, 2048); arc_set_post(&(arc_post){ .tonemap = true, .exposure = 1.25f, .fxaa = true, .ssao = 0.6f, .ssao_ambient = true, .bloom = 0.3f, .bloom_threshold = 1 });
    arc_terrain_draw(land, 0xFFFFFF); arc_flora_draw(grass); arc_scene_draw(scene); arc_fauna_draw(herds, alpha);
    arc_m4 m = arc_physics_matrix(world, ball); m.m[12] = p.x; m.m[13] = p.y; m.m[14] = p.z; arc_draw_mesh(ball_mesh, arc_m4_mul(m, arc_m4_scale(arc_v3_make(0.9f, 0.9f, 0.9f))), 0xFFFFFF);
    for (int i = -1, k = 0; (i = arc_scene_next(scene, "coin", i + 1)) >= 0 && k < COINS; k++) if (!taken[k]) arc_draw_mesh_ex(coin_mesh, arc_m4_chain(4, arc_m4_translate(arc_v3_add(arc_scene_at(scene, i)->pos, arc_v3_make(0, 0.7f, 0))), arc_m4_rotate_y(spin + (float)i), arc_m4_rotate_x(ARC_PI / 2), arc_m4_scale(arc_v3_make(0.8f, 0.1f, 0.8f))), 0xFFFFFF, 0.25f);
    char t[96]; float k = arc_dpi_scale(); snprintf(t, sizeof t, "COINS %d", got); arc_draw_text(20 * k, 20 * k, 3 * k, 0xFFFFFF, t); arc_draw_text(20 * k, (float)arc_height() - 36 * k, 2 * k, 0xD0E0F0, "WASD roll   SPACE jump   R back to the start   F2 edit the scene");
    if (won) arc_draw_text((float)arc_width() * 0.5f - 190 * k, 120 * k, 5 * k, 0xFFD040, "YOU MADE IT");
}
static bool command(const char *name, int argc, const char **argv) {   /* argv: the words after the name */
    float a[3] = { 0, 0, 0 }; for (int i = 0; i < argc && i < 3; i++) a[i] = (float)atof(argv[i]);
    if (!strcmp(name, "tp") && argc > 1) { arc_v3 p = { a[0], 0, a[1] }; arc_hit h; p.y = arc_terrain_height(land, p.x, p.z); if (arc_scene_ray(scene, arc_v3_make(p.x, 200, p.z), arc_v3_make(0, -1, 0), 400, &h) >= 0) p.y = arc_maxf(p.y, h.point.y); p.y += 0.6f; ball_put(p, NULL); return true; }
    if (!strcmp(name, "roll") && argc > 2) { push_x = a[0]; push_z = a[1]; push_t = a[2]; return true; }
    if (!strcmp(name, "restart")) { restart(); return true; }
    return false;
}
static void dump(arc_json *j) { arc_v3 p = ball_pos(); arc_json_num_k(j, "x", p.x); arc_json_num_k(j, "y", p.y); arc_json_num_k(j, "z", p.z); arc_json_num_k(j, "above", p.y - arc_terrain_height(land, p.x, p.z)); arc_json_int_k(j, "coins", coins); arc_json_int_k(j, "got", got); arc_json_bool_k(j, "won", won); arc_json_num_k(j, "hour", day.hour); arc_animal a; arc_json_int_k(j, "animals", arc_fauna_count(herds)); if (arc_fauna_animal(herds, 0, &a)) { arc_json_num_k(j, "animal_x", a.pos.x); arc_json_num_k(j, "animal_z", a.pos.z); arc_json_int_k(j, "animal_kind", a.kind); } }
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "Scene", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .command = command, .dump = dump, .dev_keys = true }; }
