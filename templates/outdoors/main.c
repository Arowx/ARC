/* {title} - an island to explore: Snapshot Isle (ARC template "outdoors").
 *
 * You camp on an island with a camera and an empty album: photograph all ten kinds of animal that live there; the album is kept between runs. Click to grab the mouse (ESC: menu). WASD walks,
 * SHIFT runs, CTRL creeps, SPACE jumps. Hold the right button to raise the camera (the wheel zooms), left button takes the picture. E gets into the boat and out
 * of it: the sheep are on their own islet. TAB opens the album, with a hint for each kind. V shows you
 * from behind. Gamepad: sticks, LT camera, RT picture, A jump, B creep, X boat, Y album, right stick pressed: view.
 *
 * Where things are:
 *   make_world()     the land (arc_land_heights, an islet added), rivers, woods, shore, animals. Another SEED, another island.
 *   KINDS            the ten animals: name, length, where to look for them (the album's hints), who lives where.
 *   Game G           all game state; the animals keep theirs in arc_fauna (saved with it). No allocation while playing.
 *   tick_player()    walking: slopes, trees, water up to the waist. tick_boat(): driving, shallows, getting in and out.
 *   judge()          what the camera sees: which animals, how large, how centred, whether they are calm: one to three stars.
 *   take_picture()   scores it (one picture, one animal: the one in the middle); draw() then renders the picture into the album's texture (photo_of).
 *   scene()          draws the world, for the screen and for the pictures. draw_you(): the person, at the wheel or on foot (V).
 *   tick_sky()       the clock (a day is DAY_MINUTES), the weather's turns, the waves that follow the wind, animal calls, surf.
 *   draw_hud()       compass, prompts, viewfinder, album. Sizes are for a 720-line window and grow with it.
 *   dump(), command()   for tests and agents: see acceptance.md. arc_var: speed, sensitivity, fov, day_minutes, distance.
 *   assets/          animals, boat, tent, person, sounds and music made with Ludo (ludo.ai); the animals are moved by ARC, no skeletons.
 * Grow it: missions (three deer in one picture, the wolf by night), a second island (SEED), fishing (arc_fauna_ray), a horse to ride (arc_draw_animal).
 */
#include "arc.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define SEED 11u
#define SIZE 520.0f
#define HALF (SIZE / 2)
#define ISLET_X 178.0f         /* the sheep's islet */
#define ISLET_Z (-172.0f)
#define ISLET_R 34.0f
#define EYE 1.65f
#define WADE 1.1f              /* how deep you can get out of the boat */
#define SWIM 1.37f             /* deeper than this you swim: the eyes stay just above the waves */
#define PIC_W 384
#define PIC_H 216
#define KIND_N ARC_ANIMAL_COUNT

static const struct { const char *name; float length; const char *hint; } KINDS[KIND_N] = {
    { "DEER", 1.75f, "Shy. Creep up on them in the grass by the woods." }, { "SHEEP", 1.35f, "On the islet west of the camp. Take the boat." }, { "COW", 2.45f, "Easy. They hardly mind you." }, { "HORSE", 2.45f, "On open grass. They run far when they run." },
    { "WOLF", 1.6f, "Listen for howling. Deer flee from it." }, { "RABBIT", 0.42f, "Small: get close, or use all of the zoom." }, { "GULL", 1.24f, "Look up. They circle all day." }, { "CROW", 0.92f, "Feeding on open ground in a flock." },
    { "DUCK", 0.84f, "On quiet water close to the shore." }, { "FISH", 0.36f, "In the shallows. Look down from the boat or the beach." } };

typedef struct { arc_v3 pos, was; float yaw, was_yaw, speed, steer, was_steer; } Boat;
typedef struct {
    arc_v3 pos, was; float yaw, pitch, vy, bob, eye, was_eye, was_lens; bool ground, creep, swim, captured, aboard, album, hold;
    float lens, zoom, was_zoom;                /* the camera: 0 down .. 1 up; zoom 1..5 */
    Boat boat; arc_v3 camp;
    bool third; float third_k, was_third, face, was_face, pace, stride, was_stride, breath;   /* seen from behind (V): the way the person faces, how fast it goes, where its clips are */
    uint8_t stars[KIND_N]; int found, pictures, last; bool done;
    int in_view, in_view_stars;                /* what the finder is on now (-1: nothing) */
    bool lens_fixed; float flash, note_t, done_t, seconds; char note[64]; uint32_t note_rgb;
    float hour, weather_t, call_t; arc_weather sky; int menu; bool sure; float menu_t;
} Game;
enum { MENU_NONE, MENU_PAUSE, MENU_OPTIONS };
static Game G;
static arc_terrain land; static arc_river rivers; static arc_flora wood; static arc_fauna animals; static arc_texture shore, photo[KIND_N], darkroom, star; static arc_water sea; static arc_flora_trunk *trunk; static int trunks;
static arc_scene *placed;   /* what was put on the island by hand: assets/isle.arcscene, F2 (with --dev) to add to it */
static arc_mesh m_boat, m_tent, m_you; static arc_anim a_you; static arc_wake wake; enum { AT_HELM, IDLE, WALK, RUN, CREEP, CROUCH, SWIMMING, TREAD, CLIPS }; static int clip[CLIPS]; static arc_font font; static arc_sound s_call[KIND_N], s_shutter, s_step, s_engine, s_surf; static arc_music music; static arc_voice v_engine, v_surf;
static bool has_photo[KIND_N], is_print[KIND_N]; static int keep_photo = -1; static uint32_t want_photo;       /* kinds whose picture the next draw() renders */
static arc_camera shot_cam[KIND_N]; static uint32_t rng = 7;
static float v_speed, v_sens, v_fov, v_day, v_dist, *SPEED, *SENS, *FOV, *DAY, *DIST; static bool opt_invert;

static float rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng >> 8) / 16777216.0f; }   /* for sounds and weather's turns */
static float smooth(float a, float b, float x) { x = arc_clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static arc_v3 aim(float yaw, float pitch) { return arc_v3_make(arc_sinf(yaw) * arc_cosf(pitch), arc_sinf(pitch), arc_cosf(yaw) * arc_cosf(pitch)); }
static float ground(float x, float z) { return arc_terrain_height(land, x, z); }
/* what you stand on there: the land, or a placed thing (a jetty, a crate) no more than a step above your feet */
static float floor_at(float x, float z, float feet) { float g = ground(x, z); arc_hit h; int i = arc_scene_ray(placed, arc_v3_make(x, feet + 0.5f, z), arc_v3_make(0, -1, 0), arc_maxf(0, feet + 0.5f - g), &h); return i >= 0 && strcmp(arc_scene_at(placed, i)->kind, "plant") ? arc_maxf(g, h.point.y) : g; }
static void say(uint32_t rgb, const char *t) { strncpy(G.note, t, sizeof G.note - 1); G.note[sizeof G.note - 1] = 0; G.note_t = 3.5f; G.note_rgb = rgb; }

/* ---- the world ---- */
static void make_world(void) {
    arc_land_desc d = { .kind = ARC_LAND_ISLAND, .seed = SEED, .size = SIZE, .samples = 321, .height = 44, .look = ARC_LOOK_GREEN }; int n = d.samples; float *h = (float *)malloc(sizeof(float) * (size_t)(n * n)); if (!h) return;
    arc_land_heights(&d, h, NULL);
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {   /* the sheep's islet, with deep water round it */
        float wx = (float)x / (float)(n - 1) * SIZE - HALF, wz = (float)z / (float)(n - 1) * SIZE - HALF, ex = wx - ISLET_X, ez = wz - ISLET_Z, r = arc_v2_len(arc_v2_make(ex, ez)) / ISLET_R + (arc_noise_fbm2(wx * 0.03f, wz * 0.03f, 3, SEED) - 0.5f) * 0.5f, *y = &h[z * n + x];
        *y += (-2.75f - *y) * (1 - smooth(1.7f, 2.3f, r)); if (r < 1.5f) *y = arc_maxf(*y, 6.5f * (1 - r * r) + (r < 1 ? 0.6f : 0));
    }
    arc_texture l[4]; arc_land_textures(ARC_LOOK_GREEN, SEED, l); static const float METRES[4] = { 6, 5, 10, 8 };
    arc_terrain_desc t = { .heights = h, .samples_x = n, .samples_z = n, .size_x = SIZE, .size_z = SIZE, .origin = { -HALF, 0, -HALF }, .layer_count = 4, .splat_sharpness = 0.55f, .cliffs = true, .splat_res = 1024 };
    for (int i = 0; i < 4; i++) { t.layers[i] = l[i]; t.layer_scale[i] = 1 / METRES[i]; }
    land = arc_terrain_create(&t); for (int i = 0; i < 4; i++) arc_texture_destroy(l[i]);
    free(h); arc_land_paint(land, ARC_LOOK_GREEN, SEED, 0, -1);
    rivers = arc_river_create(land, &(arc_river_desc){ .streams = 4 });
    /* the camp: the first gentle ground above a southern beach */
    G.camp = arc_v3_make(0, 0, -100); float best = 1e9f;
    for (float x = -70; x <= 70; x += 5) for (float z = -HALF + 20; z < 0; z += 3) { float y = ground(x, z); if (y < 1.5f) continue; float s = fabsf(ground(x + 3, z) - ground(x - 3, z)) + fabsf(ground(x, z + 3) - ground(x, z - 3)) + fabsf(x) * 0.012f + (arc_river_at(rivers, x, z, NULL) ? 9.0f : 0); if (y < 4 && s < best) { best = s; G.camp = arc_v3_make(x, y, z); } break; }
    for (int i = 0; i < 12; i++) arc_terrain_flatten(land, G.camp.x, G.camp.z, 7, G.camp.y, 1);   /* a level place for the tent */
    wood = arc_flora_create(land, &(arc_flora_desc){ .kind = ARC_FLORA_WOODLAND, .seed = SEED, .water = true, .trees = 0.8f, .distance = 55 * *DIST, .keep_off = { { G.camp.x, 9, G.camp.z } }, .keep_off_count = 1 });
    trunks = arc_flora_tree_count(wood); trunk = (arc_flora_trunk *)malloc(sizeof(arc_flora_trunk) * (size_t)arc_maxi(trunks, 1)); if (!trunk) trunks = 0;
    for (int i = 0; i < trunks; i++) trunk[i] = arc_flora_tree(wood, i);
    shore = arc_water_shore_bake_terrain(land, 0, 320, 40, (arc_texture){ 0 });
    sea = arc_water_default(); sea.deep = 2.7f; sea.shallow_rgb = 0x4CC8B8; sea.mid_rgb = 0x2A9CA8; sea.mid_depth = 1.2f; sea.deep_rgb = 0x0E4664; sea.clarity = 0.88f; sea.foam_width = 0.03f; sea.wave_scale = 0.7f; sea.x0 = sea.z0 = -3000; sea.x1 = sea.z1 = 3000;
    sea.shore_sdf = shore; sea.shore_reach = 40; sea.shore_x0 = sea.shore_z0 = -HALF; sea.shore_x1 = sea.shore_z1 = HALF; sea.swell_length = 26; sea.wave_dir_x = 0.35f; sea.wave_dir_z = 1;
}
static void make_animals(void) {
    arc_fauna_destroy(animals);
    animals = arc_fauna_create(&(arc_fauna_desc){ .terrain = land, .flora = wood, .rivers = rivers, .water = true, .seed = SEED, .distance = *DIST, .scene = placed, .group_count = 13,
        .group = { { ARC_ANIMAL_DEER }, { ARC_ANIMAL_DEER, 6 }, { ARC_ANIMAL_SHEEP, 9, { ISLET_X, 0, ISLET_Z }, 18 }, { ARC_ANIMAL_COW, 5 }, { ARC_ANIMAL_HORSE, 5 }, { ARC_ANIMAL_WOLF, 3 }, { ARC_ANIMAL_RABBIT, 7 }, { ARC_ANIMAL_RABBIT, 6 },
                   { ARC_ANIMAL_GULL, 9, { G.camp.x, 0, G.camp.z - 10 }, 30 }, { ARC_ANIMAL_CROW, 9 }, { ARC_ANIMAL_DUCK, 7 }, { ARC_ANIMAL_FISH, 24, { G.camp.x + 25, 0, G.camp.z - 25 }, 25 }, { ARC_ANIMAL_FISH, 24 } } });
}
static void placed_changed(void *user) { (void)user; if (arc_fauna_stale(animals)) make_animals(); }   /* animals put down with F2 join the others */
static void reset(void) {
    arc_v3 camp = G.camp; memset(&G, 0, sizeof G); G.camp = camp; G.zoom = G.was_zoom = 2; G.last = G.in_view = -1; G.hour = 8; G.weather_t = 90; G.call_t = 4; G.eye = G.was_eye = EYE;
    G.pos = arc_v3_make(camp.x + 5, 0, camp.z + 7); G.pos.y = ground(G.pos.x, G.pos.z); G.was = G.pos; G.ground = true; G.yaw = -2.6f; G.pitch = -0.08f;   /* the camp, the boat and the sea */
    float bz = camp.z; while (ground(camp.x - 7, bz) > -1.0f && bz > -HALF + 5) bz -= 1;
    G.boat.pos = G.boat.was = arc_v3_make(camp.x - 7, 0, bz); G.boat.yaw = G.boat.was_yaw = 2.4f;
    G.sky.terrain = land; G.sky.water = true; G.sky.wind_turn = 70; arc_weather_change(&G.sky, ARC_WEATHER_CLOUDY, 0);
    memset(has_photo, 0, sizeof has_photo); want_photo = 0; keep_photo = -1; rng = 7; make_animals(); say(0xFFFFFF, "Fill the album: ten kinds live here");
}

/* ---- options, kept between runs ---- */
typedef struct { int version, sens, fov, effects, music, distance; bool invert, fullscreen; } Options;
static Options options_now(void) { return (Options){ 1, (int)(*SENS * 100 + 0.5f), (int)(*FOV + 0.5f), (int)(arc_bus_volume(ARC_BUS_SFX) * 100 + 0.5f), (int)(arc_bus_volume(ARC_BUS_MUSIC) * 100 + 0.5f), (int)(*DIST * 100 + 0.5f), opt_invert, arc_window_fullscreen() }; }
static void options_apply(const Options *o) {
    *SENS = (float)o->sens / 100; *FOV = (float)o->fov; arc_set_bus_volume(ARC_BUS_SFX, (float)o->effects / 100); arc_set_bus_volume(ARC_BUS_MUSIC, (float)o->music / 100); *DIST = (float)o->distance / 100; opt_invert = o->invert;
    arc_set_lod_bias(*DIST); if (o->fullscreen != arc_window_fullscreen()) arc_window_toggle_fullscreen();
}
static void options_load(void) { size_t n = 0; uint8_t *d = arc_load("options", arc_frame(), &n); Options o; if (d && n == sizeof o) { memcpy(&o, d, sizeof o); if (o.version == 1) options_apply(&o); } }

/* ---- the album, kept between runs: "album" (stars and times) and a JPEG for each picture ---- */
typedef struct { int version; uint32_t seed; int pictures; float seconds; uint8_t done, stars[KIND_N]; } Album;
static bool album_kept(void) { return !arc_headless() || arc_arg_flag("album"); }   /* (tests start with an empty one) */
static const char *photo_key(int i) { return arc_fmt("photo_%d", i); }
static void album_save(void) {
    if (!album_kept()) return;
    Album a; memset(&a, 0, sizeof a); a.version = 1; a.seed = SEED; a.pictures = G.pictures; a.seconds = G.seconds; a.done = G.done; memcpy(a.stars, G.stars, sizeof a.stars); arc_save("album", &a, sizeof a);
}
static void album_load(void) {
    size_t n = 0; uint8_t *d = arc_load("album", arc_frame(), &n); Album a; if (!d || n != sizeof a) return;
    memcpy(&a, d, sizeof a); if (a.version != 1 || a.seed != SEED) return;
    G.pictures = a.pictures; G.seconds = a.seconds; G.done = a.done != 0; memcpy(G.stars, a.stars, sizeof G.stars);
    for (int i = 0; i < KIND_N; i++) {
        if (!G.stars[i]) continue;
        G.found++; int w, h; uint8_t *px = NULL; if ((d = arc_load(photo_key(i), arc_frame(), &n)) != NULL) px = arc_image_decode(d, n, &w, &h);
        if (px) { arc_texture_destroy(photo[i]); photo[i] = arc_texture_create(w, h, px, true); is_print[i] = false; has_photo[i] = photo[i].id != 0; free(px); }
    }
    if (G.found) say(0xFFFFFF, arc_fmt("Welcome back: %d of %d in the album", G.found, KIND_N));
}
static void album_clear(void) { album_save(); if (album_kept()) for (int i = 0; i < KIND_N; i++) arc_save_remove(photo_key(i)); }   /* after reset() */

/* ---- the photograph ---- */
static float half_fov(void) { float wide = *FOV * 0.5f * ARC_PI / 180, k = 1 + (G.zoom - 1) * G.lens; return atanf(tanf(wide) / k); }
static arc_m4 boat_matrix(const Boat *b, arc_v3 p, float yaw) { (void)b; return arc_water_float(&sea, arc_v3_make(p.x, -0.42f, p.z), yaw, 5.6f, 2.0f); }
static arc_v3 eye_pos(arc_v3 p, float eye) { if (!G.aboard) return arc_v3_make(p.x, p.y + eye, p.z); return arc_m4_mul_point(boat_matrix(&G.boat, G.boat.pos, G.boat.yaw), arc_v3_make(0, 2.35f, 1.5f)); }   /* aboard: standing at the bow */
static bool clear_line(arc_v3 a, arc_v3 b) {   /* no hill and no trunk between */
    arc_v3 d = arc_v3_sub(b, a); float len = arc_v3_len(d); int n = arc_clampi((int)(len / 1.5f), 4, 90);
    for (int i = 1; i < n; i++) { arc_v3 p = arc_v3_madd(a, d, (float)i / (float)n); if (ground(p.x, p.z) > p.y + 0.05f) return false; }
    float l2 = arc_maxf(d.x * d.x + d.z * d.z, 1e-4f); for (int i = 0; i < trunks; i++) { float ex = trunk[i].pos.x - a.x, ez = trunk[i].pos.z - a.z, t = (ex * d.x + ez * d.z) / l2; if (t < 0.02f || t > 0.98f) continue; ex -= d.x * t; ez -= d.z * t; if (ex * ex + ez * ez < trunk[i].radius * trunk[i].radius) return false; }
    return true;
}
/* what a picture taken now would be of: the animal nearest the middle (-1: nobody). stars: 1 it is there, 2 a good size, 3 large, well placed and calm */
static int judge(int *star_n) {
    int kind = -1; *star_n = 0; arc_v3 e = eye_pos(G.pos, G.eye), f = aim(G.yaw, G.pitch), r = arc_v3_make(-arc_cosf(G.yaw), 0, arc_sinf(G.yaw)), u = arc_v3_cross(r, f); float th = tanf(half_fov()), near_ = 1e9f; arc_animal a;
    for (int i = 0; i < arc_fauna_count(animals); i++) {
        if (!arc_fauna_animal(animals, i, &a)) continue;
        arc_v3 p = arc_v3_make(a.pos.x, a.pos.y + (a.kind <= ARC_ANIMAL_RABBIT ? a.height * 0.6f : 0.1f), a.pos.z), d = arc_v3_sub(p, e); float dist = arc_v3_dot(d, f); if (dist < 0.8f || dist > 140) continue;
        float x = arc_v3_dot(d, r) / (dist * th * 1.7778f), y = arc_v3_dot(d, u) / (dist * th), big = KINDS[a.kind].length / (2 * dist * th), off = arc_maxf(fabsf(x), fabsf(y)); if (off > 0.92f || big < 0.05f) continue;
        int s = 1 + (big > 0.22f) + (big > 0.38f && off < 0.5f && !a.scared); if (kind == (int)a.kind ? s < *star_n || (s == *star_n && off >= near_) : off >= near_) continue;   /* of one herd the best one counts */
        if (!clear_line(e, p)) continue;
        near_ = off; kind = (int)a.kind; *star_n = s;
    }
    return kind;
}
static arc_camera view(float alpha);
static void take_picture(void) {
    int n, k = judge(&n); G.pictures++; G.flash = 1; arc_play_bus(s_shutter, ARC_BUS_SFX, 0.8f, 0); 
    if (k < 0) say(0xD0D8E0, "Nobody in the picture"); else if (n <= G.stars[k]) say(0xD0D8E0, G.stars[k] == 3 ? "You have a perfect one" : arc_fmt("%s: you have one as good. %s", KINDS[k].name, n == 1 ? "Get closer" : "Closer, and do not scare it"));
    else { if (!G.stars[k]) G.found++; G.stars[k] = (uint8_t)n; G.last = k; want_photo |= 1u << k; G.was = G.pos; G.was_eye = G.eye; G.was_lens = G.lens; shot_cam[k] = view(1); say(0xFFD060, arc_fmt("%s: %s", KINDS[k].name, n == 3 ? "a perfect picture!" : n == 2 ? "a good picture" : "in the album. Closer is better")); }
    if (G.found == KIND_N && !G.done) { G.done = true; G.done_t = 9; G.note_t = 0; }
    album_save();
}

/* ---- walking and the boat ---- */
static arc_v2 stick(void) {   /* x: right, y: ahead */
    arc_v2 m = { (arc_key_down(ARC_KEY_D) ? 1.0f : 0) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0) + arc_pad_axis(ARC_AXIS_LX), (arc_key_down(ARC_KEY_W) ? 1.0f : 0) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0) - arc_pad_axis(ARC_AXIS_LY) };
    float l = arc_v2_len(m); return l > 1 ? arc_v2_scale(m, 1 / l) : l < 0.12f ? arc_v2_make(0, 0) : m;
}
/* the tent: 3.2 by 3.8 m, open towards the sea, high enough to stand (stooping) along its middle */
#define TENT_YAW (ARC_PI + 0.3f)
static arc_v2 in_tent(float x, float z) { float s = arc_sinf(TENT_YAW), c = arc_cosf(TENT_YAW); x -= G.camp.x; z -= G.camp.z; return arc_v2_make(x * c - z * s, x * s + z * c); }   /* across, along: + the door */
static bool tent_stops(float x, float z) { arc_v2 p = in_tent(x, z); return fabsf(p.x) < 1.8f && fabsf(p.y) < 2.0f && !(fabsf(p.x) < 0.62f && p.y > -1.2f); }
static bool standable(float x, float z) { return fabsf(x) < HALF - 4 && fabsf(z) < HALF - 4 && ground(x, z) > -WADE; }
static void tick_player(float dt) {
    arc_v2 m = stick(); G.creep = arc_key_down(ARC_KEY_CTRL) || arc_pad_down(0, ARC_PAD_B); bool run = (arc_key_down(ARC_KEY_SHIFT) || arc_pad_down(0, ARC_PAD_LSTICK)) && !G.creep && G.lens < 0.5f; float g = floor_at(G.pos.x, G.pos.z, G.pos.y), deep = arc_clampf(-g / WADE, 0, 1);
    float v = *SPEED * (G.swim && run ? 0.75f : 1) * (G.creep ? 0.4f : run ? 1.75f : 1) * (G.lens > 0.5f ? 0.45f : 1) * (1 - 0.55f * deep), l = arc_v2_len(m);
    arc_v3 step = arc_v3_make((arc_sinf(G.yaw) * m.y - arc_cosf(G.yaw) * m.x) * v * dt, 0, (arc_cosf(G.yaw) * m.y + arc_sinf(G.yaw) * m.x) * v * dt);
    for (int a = 0; a < 2; a++) {   /* one axis after the other: along a cliff or the deep, not stuck on it */
        arc_v3 n = G.pos; if (a) n.z += step.z; else n.x += step.x;
        float h = floor_at(n.x, n.z, G.pos.y), rise = h - g, way = fabsf(a ? step.z : step.x), side = a ? step.z : step.x; if (way > 0 && arc_scene_ray(placed, arc_v3_make(G.pos.x, G.pos.y + 0.55f, G.pos.z), a ? arc_v3_make(0, 0, side > 0 ? 1.0f : -1.0f) : arc_v3_make(side > 0 ? 1.0f : -1.0f, 0, 0), way + 0.3f, NULL) >= 0) continue;   /* a wall */
        if (fabsf(n.x) < HALF - 4 && fabsf(n.z) < HALF - 4 && (rise < way * 1.35f + 1e-5f || h > ground(n.x, n.z) || G.pos.y > h + 0.2f || G.swim) && !(tent_stops(n.x, n.z) && !tent_stops(G.pos.x, G.pos.z))) { G.pos.x = n.x; G.pos.z = n.z; g = h; }
    }
    for (int i = 0; i < trunks; i++) { float ex = G.pos.x - trunk[i].pos.x, ez = G.pos.z - trunk[i].pos.z, d2 = ex * ex + ez * ez, r = trunk[i].radius + 0.32f; if (d2 < r * r && d2 > 1e-6f) { float d = arc_sqrtf(d2); G.pos.x += ex / d * (r - d); G.pos.z += ez / d * (r - d); } }
    arc_water_spot sp; g = floor_at(G.pos.x, G.pos.z, G.pos.y); G.swim = false; if (g < -SWIM + 1 && arc_water_at(&sea, G.pos.x, G.pos.z, &sp) && g < sp.y - SWIM) { g = sp.y - SWIM; G.swim = true; }   /* afloat: carried by the waves */
    if (G.ground && (arc_key_pressed(ARC_KEY_SPACE) || arc_pad_pressed(0, ARC_PAD_A)) && deep < 0.5f) { G.vy = 4.6f; G.ground = false; }
    if (!G.ground) { G.vy -= 13 * dt; G.pos.y += G.vy * dt; if (G.pos.y <= g) { if (deep > 0.2f && G.vy < -2) arc_water_splash(arc_v3_make(G.pos.x, sea.level, G.pos.z), 0.15f * -G.vy); G.pos.y = g; G.vy = 0; G.ground = true; } } else if (G.pos.y > g + 0.45f && !G.swim) G.ground = false; else G.pos.y = g;
    float bob = G.bob; if (G.ground && l > 0) { G.bob += v * l * dt * (G.swim ? 0.45f : 0.62f); if ((int)G.bob != (int)bob && deep > 0.05f) { arc_water_spot q; arc_water_at(&sea, G.pos.x, G.pos.z, &q); float to = G.swim ? 1.2f : 0.3f; arc_water_splash(arc_v3_make(G.pos.x + arc_sinf(G.face) * to, q.y, G.pos.z + arc_cosf(G.face) * to), G.swim ? 0.22f : run ? 0.25f : 0.1f); }
        if ((int)G.bob != (int)bob) arc_play_ex(s_step, (G.creep ? 0.05f : run ? 0.3f : 0.16f) * (deep > 0.1f ? 1.6f : 1), 0, (deep > 0.1f ? 0.6f : 0.85f) + 0.3f * rnd(), false); }
    if (l > 0 || !G.ground) arc_fauna_scare(animals, G.pos, G.creep ? -0.3f : run ? -1.3f : -0.75f); else arc_fauna_scare(animals, G.pos, -0.15f);   /* they notice you by how you move */
}
static bool boat_near(void) { return !G.aboard && arc_v2_len(arc_v2_make(G.pos.x - G.boat.pos.x, G.pos.z - G.boat.pos.z)) < 4.5f; }
static bool landing(arc_v3 *out) { for (float r = 2; r < 7.5f; r += 0.5f) for (int k = 0; k < 16; k++) { float a = G.boat.yaw + (float)k * ARC_TAU / 16, x = G.boat.pos.x + arc_sinf(a) * r, z = G.boat.pos.z + arc_cosf(a) * r; float y = floor_at(x, z, 0.6f); if (fabsf(x) < HALF - 4 && fabsf(z) < HALF - 4 && y > -0.8f) { *out = arc_v3_make(x, y, z); return true; } } return false; }
static void tick_boat(float dt) {
    Boat *b = &G.boat; arc_v2 m = G.aboard ? stick() : arc_v2_make(0, 0); b->speed += (m.y * (m.y > 0 ? 9.0f : 3.5f) - b->speed) * arc_minf((fabsf(m.y) > 0 ? 0.7f : 0.5f) * dt, 1); if (!G.aboard && fabsf(b->speed) < 0.05f) b->speed = 0;
    b->steer += (m.x - b->steer) * arc_minf(6 * dt, 1); float turn = -m.x * (0.25f + 0.09f * fabsf(b->speed)) * dt * (b->speed < -0.2f ? -1.0f : 1.0f); b->yaw = arc_wrap_angle(b->yaw + turn); if (G.lens < 0.5f) G.yaw = arc_wrap_angle(G.yaw + turn);   /* the view turns with it */
    float nx = b->pos.x + arc_sinf(b->yaw) * b->speed * dt, nz = b->pos.z + arc_cosf(b->yaw) * b->speed * dt, bow = b->speed >= 0 ? 2.2f : -2.2f, hx = nx + arc_sinf(b->yaw) * bow, hz = nz + arc_cosf(b->yaw) * bow;
    if (fabsf(nx) > HALF - 8 || fabsf(nz) > HALF - 8 || (ground(hx, hz) > -0.55f && ground(hx, hz) > ground(b->pos.x + arc_sinf(b->yaw) * bow, b->pos.z + arc_cosf(b->yaw) * bow))) { if (fabsf(b->speed) > 2) arc_play_bus(s_step, ARC_BUS_SFX, 0.8f, 0); b->speed *= -0.15f; } else { b->pos.x = nx; b->pos.z = nz; }
    arc_wake_tick(wake, &sea, b->pos, b->yaw, b->speed);
    if (G.aboard) { G.pos = arc_v3_make(b->pos.x, 0, b->pos.z); if (fabsf(b->speed) > 0.5f) arc_fauna_scare(animals, G.pos, fabsf(b->speed) > 3 ? -0.8f : -0.4f); }
}
/* the person seen from behind: which way it faces, how far its stride has got */
static void tick_you(float dt) {
    arc_v3 d = arc_v3_sub(G.pos, G.was); float v = G.aboard ? 0 : arc_sqrtf(d.x * d.x + d.z * d.z) / dt; G.pace += (v - G.pace) * arc_minf(10 * dt, 1);
    if (v > 0.3f) G.face = arc_wrap_angle(G.face + arc_wrap_angle(arc_atan2f(d.x, d.z) - G.face) * arc_minf(12 * dt, 1));
    arc_v2 t = in_tent(G.pos.x, G.pos.z); bool under = fabsf(t.x) < 1 && t.y > -2 && t.y < 2.6f;   /* in the tent there is no room behind you */
    G.stride += dt * G.pace; G.breath += dt; G.third_k = arc_clampf(G.third_k + (G.third && !G.aboard && !under ? 4.0f : -4.0f) * dt, 0, 1);
}
static void look(float dt) {
    if (!G.captured && !arc_headless() && arc_key_pressed(ARC_MOUSE_LEFT)) { G.captured = true; G.hold = true; }
    arc_mouse_capture(G.captured); float k = *SENS * 0.0024f * (tanf(half_fov()) / tanf(*FOV * 0.5f * ARC_PI / 180)), inv = opt_invert ? -1.0f : 1.0f; arc_v2 d = arc_mouse_captured() ? arc_mouse_delta() : arc_v2_make(0, 0);
    G.yaw = arc_wrap_angle(G.yaw - d.x * k - arc_pad_axis(ARC_AXIS_RX) * 2.6f * dt * (1 - 0.6f * G.lens)); G.pitch = arc_clampf(G.pitch - (d.y * k + arc_pad_axis(ARC_AXIS_RY) * 1.8f * dt * (1 - 0.6f * G.lens)) * inv, -1.45f, 1.45f);
}

/* ---- the sky, the sea, the sounds ---- */
static void tick_sky(float dt) {
    bool night = G.hour < 5 || G.hour > 19.5f; G.hour += dt * 24 / (*DAY * 60) * (night ? 4 : 1);   /* nights are short */ if (G.hour >= 24) G.hour -= 24;
    G.weather_t -= dt; if (G.weather_t <= 0) { static const arc_weather_kind NEXT[8] = { ARC_WEATHER_CLEAR, ARC_WEATHER_CLEAR, ARC_WEATHER_CLOUDY, ARC_WEATHER_CLOUDY, ARC_WEATHER_OVERCAST, ARC_WEATHER_DRIZZLE, ARC_WEATHER_RAIN, ARC_WEATHER_STORM }; arc_weather_change(&G.sky, NEXT[(int)(rnd() * 8) & 7], 25); G.weather_t = 70 + 80 * rnd(); }
    arc_weather_tick(&G.sky); arc_water_wind(&sea, G.sky.now.wind * 0.8f);
    float by = 0; for (int k = 0; k < 8; k++) { float a = (float)k * ARC_TAU / 8; for (int r = 1; r < 4; r++) if (ground(G.pos.x + arc_sinf(a) * (float)r * 12, G.pos.z + arc_cosf(a) * (float)r * 12) < 0) by = arc_maxf(by, 1 - (float)(r - 1) * 0.36f); }
    static float surf; surf += (by - surf) * arc_minf(dt, 1); if (!arc_voice_playing(v_surf)) v_surf = arc_play_ex(s_surf, 0, 0, 1, true);
    arc_voice_set_volume(v_surf, surf * (0.25f + 0.2f * arc_clampf(sea.swell, 0, 1)));
    if (G.aboard) { if (!arc_voice_playing(v_engine)) v_engine = arc_play_ex(s_engine, 0, 0, 1, true); float k = arc_clampf(fabsf(G.boat.speed) / 9, 0, 1); arc_voice_set_volume(v_engine, 0.10f + 0.22f * k); arc_voice_set_pitch(v_engine, 0.7f + 0.55f * k); } else if (arc_voice_playing(v_engine)) arc_voice_stop(v_engine);
    G.call_t -= dt; if (G.call_t <= 0) {   /* somebody near enough calls */
        G.call_t = 2.5f + 5 * rnd(); arc_animal a; int n = arc_fauna_count(animals); for (int t = 0; t < 12 && n; t++) { int i = (int)(rnd() * (float)n) % n; if (!arc_fauna_animal(animals, i, &a) || !s_call[a.kind].id || arc_v3_dist(a.pos, G.pos) > (a.kind == ARC_ANIMAL_WOLF ? 220.0f : 90.0f)) continue;
            arc_voice v = arc_play_3d_ex(s_call[a.kind], a.pos, 0.7f, 0.92f + 0.16f * rnd(), false); arc_voice_set_range(v, a.kind == ARC_ANIMAL_WOLF ? 40.0f : 8.0f, a.kind == ARC_ANIMAL_WOLF ? 260.0f : 110.0f); break; }
    }
}

/* ---- the menu: ESC or START ---- */
static void menu_open(int menu) { G.menu = menu; G.sure = false; if (menu) G.captured = false; else { G.captured = arc_pad_in_use() < 0 && !arc_headless(); G.hold = true; } arc_mouse_capture(G.captured); }
static void tick_menu(void) {
    arc_ui_scale_auto(1280, 720, 0.75f, 4); if (font.id) arc_ui_set_font(font, 24.0f / (float)arc_font_size(font));
    bool back = arc_ui_back_pressed(), start = arc_pad_pressed(0, ARC_PAD_START);
    if (G.menu == MENU_PAUSE) {
        arc_ui_begin_anchored("", ARC_ANCHOR_CENTER, 0, 40, 340, 0);
        if (arc_ui_button("Resume") || back || start) menu_open(MENU_NONE);
        if (arc_ui_button("Options")) menu_open(MENU_OPTIONS);
        if (arc_ui_button(G.sure ? "Restart: empty the album?" : "Restart")) { if (G.sure) { reset(); album_clear(); menu_open(MENU_NONE); } else G.sure = true; }
#ifndef __EMSCRIPTEN__
        if (arc_ui_button("Quit")) arc_quit();
#endif
        arc_ui_end();
    } else {
        Options o = options_now(); bool ch = false; arc_ui_begin_anchored("", ARC_ANCHOR_CENTER, 0, 40, 420, 0);
        ch |= arc_ui_slider_int("Look speed", &o.sens, 20, 300); ch |= arc_ui_slider_int("Field of view", &o.fov, 50, 100); ch |= arc_ui_slider_int("Detail distance", &o.distance, 40, 200);
        ch |= arc_ui_slider_int("Effects volume", &o.effects, 0, 100); ch |= arc_ui_slider_int("Music volume", &o.music, 0, 100); ch |= arc_ui_toggle("Invert up and down", &o.invert); ch |= arc_ui_toggle("Full screen", &o.fullscreen);
        if (arc_ui_button("Back") || back) menu_open(MENU_PAUSE);
        arc_ui_end(); if (start) menu_open(MENU_NONE);
        if (ch) { options_apply(&o); arc_save("options", &o, sizeof o); }
    }
}

static void tick(void) {
    float dt = arc_dt(); G.menu_t = arc_clampf(G.menu_t + (G.menu ? 0.12f : -0.2f), 0, 1); G.was = G.pos; G.was_eye = G.eye; G.was_lens = G.lens; G.was_zoom = G.zoom; G.boat.was = G.boat.pos; G.boat.was_yaw = G.boat.yaw; G.boat.was_steer = G.boat.steer; G.was_third = G.third_k; G.was_face = G.face; G.was_stride = G.stride;
    if (!G.menu && (arc_key_pressed(ARC_KEY_ESCAPE) || arc_pad_pressed(0, ARC_PAD_START))) { if (G.album) G.album = false; else menu_open(MENU_PAUSE); return; }
    if (G.menu) { tick_menu(); return; }
    if (arc_key_pressed(ARC_KEY_TAB) || arc_pad_pressed(0, ARC_PAD_Y)) G.album = !G.album;
    if (arc_key_pressed(ARC_KEY_V) || arc_pad_pressed(0, ARC_PAD_RSTICK)) G.third = !G.third;
    G.seconds += G.done ? 0 : dt; look(dt); if (G.hold && !arc_key_down(ARC_MOUSE_LEFT)) G.hold = false;
    if ((arc_key_pressed(ARC_KEY_E) || arc_pad_pressed(0, ARC_PAD_X)) && !G.album) {
        arc_v3 at; if (boat_near()) { G.aboard = true; G.ground = true; G.vy = 0; G.yaw = G.boat.yaw; G.pitch = -0.05f; G.pos = G.was = arc_v3_make(G.boat.pos.x, 0, G.boat.pos.z); } else if (G.aboard && landing(&at)) { G.aboard = false; G.pos = G.was = at; G.boat.speed *= 0.3f; } else if (G.aboard) { G.aboard = false; G.pos.x += arc_cosf(G.boat.yaw) * 1.8f; G.pos.z -= arc_sinf(G.boat.yaw) * 1.8f; G.pos.y = -SWIM; G.was = G.pos; G.boat.speed *= 0.3f; arc_water_splash(arc_v3_make(G.pos.x, 0.05f, G.pos.z), 1.1f); }   /* over the side */
    }
    bool up = (G.lens_fixed || arc_key_down(ARC_MOUSE_RIGHT) || arc_key_down(ARC_KEY_C) || arc_pad_axis(ARC_AXIS_LT) > 0.4f) && !G.album; if (up && G.swim && !G.aboard) { up = false; if (G.note_t <= 0) say(0xD0D8E0, "Not in the water: the camera must stay dry"); } G.lens = arc_clampf(G.lens + (up ? 5.0f : -6.0f) * dt, 0, 1);
    float w = arc_mouse_wheel() + (arc_key_pressed(ARC_KEY_X) ? 1.0f : 0) - (arc_key_pressed(ARC_KEY_Z) ? 1.0f : 0) + (arc_pad_pressed(0, ARC_PAD_RB) ? 1.0f : 0) - (arc_pad_pressed(0, ARC_PAD_LB) ? 1.0f : 0); if (G.lens > 0.5f && w != 0) G.zoom = arc_clampf(G.zoom * (w > 0 ? 1.18f : 1 / 1.18f), 1, 6);
    if (!G.aboard) tick_player(dt);
    tick_you(dt); tick_boat(dt); arc_v2 tent = in_tent(G.pos.x, G.pos.z); bool stoop = fabsf(tent.x) < 1 && tent.y > -2 && tent.y < 2.3f; G.eye += ((!G.aboard && !G.swim ? G.creep ? 1.0f : stoop ? 1.3f : EYE : EYE) - G.eye) * arc_minf(9 * dt, 1);
    arc_fauna_tick(animals, &sea); tick_sky(dt);
    static bool trig; bool rt = arc_pad_axis(ARC_AXIS_RT) > 0.5f; if (G.lens > 0.8f && ((arc_key_pressed(ARC_MOUSE_LEFT) && !G.hold) || arc_key_pressed(ARC_KEY_ENTER) || (rt && !trig))) take_picture();
    trig = rt; G.in_view = G.lens > 0.6f ? judge(&G.in_view_stars) : -1;
    G.flash = arc_maxf(G.flash - 3.5f * dt, 0); G.note_t = arc_maxf(G.note_t - dt, 0); G.done_t = arc_maxf(G.done_t - dt, 0);
}

/* ---- drawing ---- */
static void draw_you(float alpha) {
    arc_anim_layer L[3]; int n = 0; float breath = G.breath - (1 - alpha) * arc_dt(), run = arc_lerpf(G.was_stride, G.stride, alpha); arc_m4 at; static arc_pose pose;
    if (G.aboard) {   /* behind the wheelhouse, hands on the wheel, leaning into the turn */
        arc_v3 bp = arc_v3_lerp(G.boat.was, G.boat.pos, alpha); float by = G.boat.was_yaw + arc_wrap_angle(G.boat.yaw - G.boat.was_yaw) * alpha, st = arc_lerpf(G.boat.was_steer, G.boat.steer, alpha);
        at = arc_m4_chain(3, boat_matrix(&G.boat, bp, by), arc_m4_translate(arc_v3_make(0, 0.5f, -0.17f)), arc_m4_rotate_z(st * 0.07f)); L[n++] = (arc_anim_layer){ clip[AT_HELM], breath, 1, true };
    } else {
        arc_v3 p = arc_v3_lerp(G.was, G.pos, alpha); float yaw = G.was_face + arc_wrap_angle(G.face - G.was_face) * alpha, v = G.pace, go = smooth(0.1f, 1.2f, v);
        if (G.swim) { L[n++] = (arc_anim_layer){ clip[TREAD], breath, 1.001f - go, true }; L[n++] = (arc_anim_layer){ clip[SWIMMING], run * 0.6f, go, true }; p.y += 0.58f + 0.40f * go; }
        else if (G.creep) { L[n++] = (arc_anim_layer){ clip[CROUCH], breath, 1.001f - go, true }; L[n++] = (arc_anim_layer){ clip[CREEP], run / 1.0f, go, true }; }
        else { float fast = smooth(3.6f, 5.8f, v), len = arc_lerpf(1.9f, 3.6f, smooth(1.5f, 6, v)); L[n++] = (arc_anim_layer){ clip[IDLE], breath, 1.001f - go, true };   /* both strides in step: metres of the way, as a share of each clip */
               L[n++] = (arc_anim_layer){ clip[WALK], run / len * arc_anim_length(a_you, clip[WALK]), go * (1 - fast), true }; L[n++] = (arc_anim_layer){ clip[RUN], run / len * arc_anim_length(a_you, clip[RUN]), go * fast, true }; }
        at = arc_m4_trs_y(p, yaw, arc_v3_make(1, 1, 1));
    }
    arc_anim_pose(a_you, L, n, &pose); arc_draw_mesh_posed(m_you, at, 0xFFFFFF, a_you, &pose);
}
static void scene(float alpha, bool picture) {
    arc_day day = { .hour = G.hour, .clouds = 0.3f, .fog = 0.0009f, .ambient = 1.7f + 3.0f * (1 - smooth(5, 7, G.hour) * (1 - smooth(17.5f, 19, G.hour))) }; arc_weather w = G.sky; w.now.clouds = arc_maxf(w.now.clouds, 0.25f); arc_weather_draw(&w, &day);
    arc_set_shadow_cascades(picture ? 1 : 3, 130); arc_set_shadows(G.pos, 60, 2048);
    if (!G.aboard) arc_push_plants(G.pos, 1.0f);
    arc_terrain_draw(land, 0xFFFFFF); arc_flora_draw(wood); arc_river_draw(rivers); arc_scene_draw(placed); arc_fauna_draw(animals, alpha);
    arc_draw_mesh(m_tent, arc_m4_trs_y(G.camp, TENT_YAW, arc_v3_make(1, 1, 1)), 0xFFFFFF);
    arc_v3 bp = arc_v3_lerp(G.boat.was, G.boat.pos, alpha); float by = G.boat.was_yaw + arc_wrap_angle(G.boat.yaw - G.boat.was_yaw) * alpha; if (!(G.aboard && (G.lens > 0.5f || picture))) arc_draw_mesh(m_boat, boat_matrix(&G.boat, bp, by), 0xFFFFFF);
    if (!picture && G.lens < 0.5f && (G.aboard || G.third_k > 0.3f || arc_scene_editing())) draw_you(alpha);
    arc_draw_water(&sea); arc_wake_draw(wake, &sea, alpha); arc_draw_particles();
}
static arc_camera view(float alpha) {
    arc_v2 m = arc_mouse_pending(); float lens = arc_lerpf(G.was_lens, G.lens, alpha), k = *SENS * 0.0024f * (tanf(half_fov()) / tanf(*FOV * 0.5f * ARC_PI / 180)), yaw = G.yaw - m.x * k, pitch = arc_clampf(G.pitch - m.y * k * (opt_invert ? -1.0f : 1.0f), -1.45f, 1.45f);
    arc_v3 f = aim(yaw, pitch), e = eye_pos(arc_v3_lerp(G.was, G.pos, alpha), arc_lerpf(G.was_eye, G.eye, alpha)); if (!G.aboard && G.lens < 0.5f) e.y += arc_sinf(G.bob * ARC_TAU) * 0.025f;
    if (G.aboard) {   /* behind the boat; the camera up: at its bow */
        arc_v3 bp = arc_v3_lerp(G.boat.was, G.boat.pos, alpha); arc_water_spot s; arc_v3 c = arc_v3_madd(arc_v3_make(bp.x, 1.7f, bp.z), f, -9.0f); c.y = arc_maxf(c.y + 1.2f, arc_maxf(ground(c.x, c.z) + 0.6f, (arc_water_at(&sea, c.x, c.z, &s), s.y + 0.8f))); e = arc_v3_lerp(c, e, smooth(0.2f, 0.9f, lens));
    } else if (G.third_k > 0 || G.was_third > 0) {   /* behind you, over the right shoulder; nearer where a hill or a wall is in the way; the camera up: your own eyes */
        float k = smooth(0, 1, arc_lerpf(G.was_third, G.third_k, alpha)) * (1 - smooth(0.1f, 0.8f, lens)), way = 3.4f; arc_v3 from = arc_v3_madd(e, arc_v3_make(-arc_cosf(yaw), 0, arc_sinf(yaw)), 0.45f * k), back = arc_v3_scale(f, -1); from.y += 0.15f * k; float d; arc_hit h;
        if (arc_terrain_raycast(land, from, back, way, &d, NULL)) way = d;
        if (arc_scene_ray(placed, from, back, way, &h) >= 0) way = h.t;
        e = arc_v3_madd(from, back, arc_maxf(0.2f, way - 0.25f) * k); e.y = arc_maxf(e.y, ground(e.x, e.z) + 0.25f);
    }
    return (arc_camera){ .eye = e, .target = arc_v3_add(e, f), .up = { 0, 1, 0 }, .fov_y = half_fov() * 2, .znear = 0.12f, .zfar = 1500 };
}
static void render_pictures(void) {   /* what take_picture() asked for: the scene once more, small, into the album */
    if (keep_photo >= 0) {   /* the print the last frame made, into the player's saves */
        uint8_t *px = (uint8_t *)malloc(PIC_W * PIC_H * 4), *jpg = NULL; size_t n = 0; if (px && arc_target_read(photo[keep_photo], px)) jpg = arc_image_encode_jpeg(px, PIC_W, PIC_H, 88, &n);
        if (jpg) arc_save(photo_key(keep_photo), jpg, n);
        free(jpg); free(px); keep_photo = -1;
    }
    if (!want_photo || arc_headless()) { for (int i = 0; i < KIND_N; i++) if (want_photo >> i & 1) has_photo[i] = true; want_photo = 0; return; }
    for (int i = 0; i < KIND_N; i++) if (want_photo >> i & 1) {
        if (!darkroom.id) darkroom = arc_target_create(PIC_W, PIC_H, true);
        if (!is_print[i]) { arc_texture_destroy(photo[i]); photo[i] = arc_target_create(PIC_W, PIC_H, false); is_print[i] = true; }   /* (it may be one from the last run) */
        arc_target_set_post(darkroom, &(arc_post){ .tonemap = true, .exposure = 1.3f, .fxaa = true }); float day = smooth(5, 8, G.hour) * (1 - smooth(18, 21, G.hour)); int c = (int)(day * 255);
        arc_target_begin(darkroom, true, 0xFF000000u | (uint32_t)(20 + c * 120 / 255) << 16 | (uint32_t)(28 + c * 155 / 255) << 8 | (uint32_t)(48 + c * 175 / 255)); arc_set_camera(&shot_cam[i]); scene(1, true); arc_target_end();
        arc_target_begin(photo[i], false, 0xFF000000u); arc_draw_sprite(darkroom, 0, 0, PIC_W, PIC_H, 0, 0, 1, 1, 0xFFFFFF); arc_target_end();   /* the print: only one surface needs the post effects */
        has_photo[i] = true; want_photo &= ~(1u << i); keep_photo = album_kept() ? i : -1; break;   /* one a frame: they share the darkroom */
    }
}
static float U = 1;
static void hud(float x, float y, float px, uint32_t rgb, int flags, const char *t) { px *= U; if (font.id) arc_font_draw_aligned(font, x, y, px / (float)arc_font_size(font), rgb, flags, t); else arc_draw_text_ex(x, y, arc_maxf(1, floorf(px / 12)), rgb, flags, t); }
static void stars(float x, float y, float s, int n) { for (int i = 0; i < 3; i++) arc_draw_sprite(star, x + (float)i * s * 1.1f, y, s, s, 0, 0, 1, 1, i < n ? 0xFFFFC840 : 0x60000000); }
static void mark(float yaw_to, float cx, float y, uint32_t rgb, const char *t) { float d = -arc_wrap_angle(yaw_to - G.yaw); if (fabsf(d) < 0.95f) hud(cx + d / 0.95f * 230 * U, y, 20, rgb, ARC_TEXT_CENTER | ARC_TEXT_SHADOW, t); }
static void draw_hud(void) {
    U = (float)arc_height() / 720; float W = (float)arc_width(), H = (float)arc_height(), cx = W / 2; const int C = ARC_TEXT_CENTER | ARC_TEXT_SHADOW, L = ARC_TEXT_SHADOW, R_ = ARC_TEXT_RIGHT | ARC_TEXT_SHADOW;
    if (G.lens > 0.5f && !G.album) {   /* the finder */
        float m = 60 * U, a = 46 * U, t = 3 * U; uint32_t c = 0xE0FFFFFF; for (int i = 0; i < 4; i++) { float x = i & 1 ? W - m : m, y = i & 2 ? H - m : m, sx = i & 1 ? -a : a, sy = i & 2 ? -a : a; arc_draw_rect(arc_minf(x, x + sx), y - t / 2, a, t, c); arc_draw_rect(x - t / 2, arc_minf(y, y + sy), t, a, c); }
        arc_draw_rect(0, 0, W, m * 0.5f, 0x90000000); arc_draw_rect(0, H - m * 0.5f, W, m * 0.5f, 0x90000000);
        for (int i = 1; i < 3; i++) { arc_draw_rect(W * (float)i / 3, m, 1, H - 2 * m, 0x28FFFFFF); arc_draw_rect(m, H * (float)i / 3, W - 2 * m, 1, 0x28FFFFFF); }
        hud(W - m - 12 * U, H - m - 38 * U, 26, 0xFFFFFF, R_, arc_fmt("x%.1f", (double)G.zoom));
        if (G.in_view >= 0) { hud(cx, H - 128 * U, 30, 0xFFFFFF, C, KINDS[G.in_view].name); stars(cx - 38 * U, H - 92 * U, 24 * U, G.in_view_stars); }
    } else if (!G.album) {
        mark(0, cx, 14 * U, 0xFFFFFF, "N"); mark(-ARC_PI / 2, cx, 14 * U, 0xC0C8D0, "E"); mark(ARC_PI, cx, 14 * U, 0xC0C8D0, "S"); mark(ARC_PI / 2, cx, 14 * U, 0xC0C8D0, "W"); arc_draw_rect(cx - 1 * U, 38 * U, 2 * U, 8 * U, 0xFFFFFFFF);   /* north is +z: ahead at yaw 0; +x is west of it on screen's left */
        if (arc_v3_dist(G.pos, G.camp) > 15) mark(arc_atan2f(G.camp.x - G.pos.x, G.camp.z - G.pos.z), cx, 36 * U, 0xFFB060, "CAMP");
        if (!G.aboard && arc_v3_dist(G.pos, G.boat.pos) > 12) mark(arc_atan2f(G.boat.pos.x - G.pos.x, G.boat.pos.z - G.pos.z), cx, 36 * U, 0x80D0FF, "BOAT");
        hud(24 * U, 18 * U, 30, 0xFFFFFF, L, arc_fmt("ALBUM %d / %d", G.found, KIND_N)); hud(W - 24 * U, 18 * U, 24, 0xFFFFFF, R_, arc_fmt("%02d:%02d", (int)G.hour, (int)((G.hour - floorf(G.hour)) * 6) * 10));
        if (G.aboard) { arc_v3 at; if (landing(&at)) hud(cx, H - 90 * U, 26, 0xFFFFFF, C, "E  STEP ASHORE"); else if (fabsf(G.boat.speed) < 1) hud(cx, H - 90 * U, 26, 0xC0D0E0, C, "E  SWIM"); } else if (boat_near()) hud(cx, H - 90 * U, 26, 0xFFFFFF, C, "E  TAKE THE BOAT");
        if (!arc_touch_pad_shown() && G.seconds < 25 && !G.found) hud(cx, H - 50 * U, 20, 0xD8E0E8, C, "RIGHT BUTTON  CAMERA     CTRL  CREEP     TAB  ALBUM     V  VIEW");
        if (!G.captured && !arc_headless() && arc_pad_in_use() < 0 && !arc_touch_pad_shown()) hud(cx, H * 0.6f, 28, 0xFFFFFF, C, "CLICK TO PLAY");
    }
    if (G.note_t > 0) hud(cx, H * 0.16f, 32, arc_rgba(G.note_rgb, arc_minf(G.note_t, 1)), C, G.note);
    if (G.done_t > 0) { int s = 0; for (int i = 0; i < KIND_N; i++) s += G.stars[i]; hud(cx, H * 0.24f, 72, 0xFFC840, C, "ALBUM FULL"); hud(cx, H * 0.24f + 84 * U, 26, 0xFFFFFF, C, arc_fmt("%d OF %d STARS    %d PICTURES    %d:%02d", s, KIND_N * 3, G.pictures, (int)G.seconds / 60, (int)G.seconds % 60)); }
    if (G.album) {
        arc_draw_rect(0, 0, W, H, 0xD0101418); hud(cx, 24 * U, 40, 0xFFFFFF, C, arc_fmt("ALBUM   %d / %d", G.found, KIND_N)); float w = 218 * U, h = w * PIC_H / PIC_W, gap = 22 * U, x0 = cx - (w * 5 + gap * 4) / 2;
        for (int i = 0; i < KIND_N; i++) {
            float x = x0 + (float)(i % 5) * (w + gap), y = (100 + 285 * (float)(i / 5)) * U; arc_draw_rect(x - 6 * U, y - 6 * U, w + 12 * U, h + 100 * U, G.stars[i] ? 0xFFF4F0E6 : 0xFF2A3038); arc_draw_rect(x, y, w, h, 0xFF1A1E24);
            if (has_photo[i] && photo[i].id) arc_draw_sprite(photo[i], x, y, w, h, 0, 0, 1, 1, 0xFFFFFF); else hud(x + w / 2, y + h / 2 - 34 * U, 56, G.stars[i] ? 0xC0C8D0 : 0x4A545E, ARC_TEXT_CENTER, G.stars[i] ? "OK" : "?");
            hud(x + 4 * U, y + h + 6 * U, 24, G.stars[i] ? 0x202428 : 0xE0E6EC, 0, KINDS[i].name); if (G.stars[i]) stars(x + w - 66 * U, y + h + 8 * U, 20 * U, G.stars[i]);
            if (font.id) arc_font_draw_wrapped(font, x + 4 * U, y + h + 38 * U, w - 8 * U, 15 * U / (float)arc_font_size(font), G.stars[i] ? 0x606468 : 0x98A4B0, 0, KINDS[i].hint);
        }
        hud(cx, H - 40 * U, 20, 0xC0C8D0, C, arc_touch_pad_shown() ? "ALBUM  CLOSE" : "TAB  CLOSE");
    }
    if (G.flash > 0) arc_draw_rect(0, 0, W, H, arc_rgba(0xFFFFFF, G.flash * G.flash * 0.9f));
    if (G.menu_t > 0) arc_draw_rect(0, 0, W, H, arc_rgba(0x101418, 0.6f * G.menu_t));
    if (G.menu) hud(cx, 62 * U, 70, 0xFFC840, C, G.menu == MENU_PAUSE ? "PAUSED" : "OPTIONS");
}
static void draw(float alpha) {
    arc_camera cam = view(alpha); render_pictures(); arc_set_camera(&cam); arc_set_listener(cam.eye, arc_v3_sub(cam.target, cam.eye), cam.up);
    arc_set_post(&(arc_post){ .bloom = 0.3f, .bloom_threshold = 1.0f, .tonemap = true, .exposure = 1.3f, .taa = true, .ssao = 0.6f, .ssao_ambient = true, .vignette = 0.25f * G.lens });
    scene(alpha, false); draw_hud();
}
/* what the scene editor (F2) may move of the running game */
static arc_v3 you_where(void *u) { (void)u; return arc_v3_make(G.pos.x, G.pos.y + 0.85f, G.pos.z); }
static void you_put(arc_v3 p, void *u) { (void)u; G.aboard = G.swim = false; G.pos = G.was = arc_v3_make(p.x, p.y - 0.85f, p.z); G.vy = 0; G.ground = false; }
static arc_v3 boat_where(void *u) { (void)u; return arc_v3_make(G.boat.pos.x, 0.6f, G.boat.pos.z); }
static void boat_put(arc_v3 p, void *u) { (void)u; G.boat.pos.x = p.x; G.boat.pos.z = p.z; G.boat.was = G.boat.pos; G.boat.speed = 0; }   /* it floats: only where, not how high */
static void init(void) {
    arc_touch_pad_label(ARC_PAD_A, "JUMP"); arc_touch_pad_label(ARC_PAD_B, "CREEP"); arc_touch_pad_label(ARC_PAD_X, "BOAT"); arc_touch_pad_label(ARC_PAD_Y, "ALBUM"); arc_touch_pad_label(ARC_PAD_RT, "PHOTO"); arc_touch_pad_label(ARC_PAD_LT, "CAMERA"); arc_touch_pad_label(ARC_PAD_RSTICK, "VIEW"); arc_touch_pad_label(ARC_PAD_LSTICK, "RUN"); arc_touch_pad_label(ARC_PAD_LB, "ZOOM-"); arc_touch_pad_label(ARC_PAD_RB, "ZOOM+");   /* on a phone */
    SPEED = arc_var("speed", &v_speed, 4.2f); SENS = arc_var("sensitivity", &v_sens, 1.0f); FOV = arc_var("fov", &v_fov, 65.0f); DAY = arc_var("day_minutes", &v_day, 18.0f); DIST = arc_var("distance", &v_dist, 1.0f);
    arc_set_linear_light(true); arc_set_shadow_softness(1.2f); options_load();
    font = arc_font_load("assets/fonts/chakra_sdf48.arcf"); m_boat = arc_mesh_load("assets/meshes/boat.arcm"); m_tent = arc_mesh_load("assets/meshes/tent.arcm"); m_you = arc_mesh_load("assets/meshes/person.arcm"); a_you = arc_anim_load("assets/meshes/person.arca");
    { static const char *const NAME[CLIPS] = { "helm", "idle", "walk", "run", "creep", "crouch", "swim", "tread" }; for (int i = 0; i < CLIPS; i++) if ((clip[i] = arc_anim_find(a_you, NAME[i])) < 0) printf("ARC error person.arca has no clip %s\n", NAME[i]); }
    wake = arc_wake_create(&(arc_wake_desc){ .length = 5.4f, .width = 1.5f }); arc_animal_models("assets/animals");
    static const char *const CALL[KIND_N] = { "deer", "sheep", "cow", "horse", "wolf", NULL, "gull", "crow", "duck", NULL }; for (int i = 0; i < KIND_N; i++) if (CALL[i]) s_call[i] = arc_sound_load(arc_fmt("assets/sfx/%s.mp3", CALL[i]));
    s_shutter = arc_sound_load("assets/sfx/shutter.mp3"); s_engine = arc_sound_load("assets/sfx/engine.opus"); s_surf = arc_sound_load("assets/sfx/surf.opus");
    { static int16_t p[4410]; float a = 0, b = 0; for (int i = 0; i < 4410; i++) { float n = rnd() * 2 - 1, t = (float)i / 4410; a += (n - a) * 0.16f; b += (a - b) * 0.5f; p[i] = (int16_t)(b * 30000 * (1 - t) * (1 - t) * arc_minf(t * 30, 1)); } s_step = arc_sound_from_pcm(p, 4410, 44100); }   /* a soft footfall */
    { static uint8_t px[64 * 64 * 4]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { float ex = ((float)x - 31.5f) / 31, ey = ((float)y - 33.5f) / 31, r = arc_sqrtf(ex * ex + ey * ey), a = fmodf(arc_atan2f(ex, -ey) + ARC_TAU, ARC_TAU / 5), q = fabsf(a - ARC_TAU / 10), edge = 0.42f * 0.951f / arc_maxf(arc_cosf(q) * 0.0f + arc_sinf(ARC_TAU / 10 - q) * (1 - 0.42f * 0.809f) + 0.42f * 0.588f * arc_cosf(ARC_TAU / 10 - q), 0.01f) * 0.62f; uint8_t *o = px + (y * 64 + x) * 4; o[0] = o[1] = o[2] = 255; o[3] = (uint8_t)(arc_clampf((edge - r) * 16 + 0.5f, 0, 1) * 255); } star = arc_texture_create(64, 64, px, true); }
    music = arc_music_load("assets/music/music.opus"); arc_music_set_volume(music, 0.35f); arc_music_play(music, true);
    make_world(); placed = arc_scene_load("assets/isle.arcscene"); if (!placed) { printf("ARC error %s\n", arc_scene_error()); placed = arc_scene_new(); }
    static const arc_scene_live live[] = { { "you", 0.85f, you_where, you_put }, { "boat", 1.2f, boat_where, boat_put } };
    arc_scene_edit(&(arc_scene_edit_desc){ .scene = placed, .path = "assets/isle.arcscene", .models = "assets/meshes", .terrain = land, .changed = placed_changed, .live = live, .live_count = 2 });
    reset(); album_load();
}

/* ---- for tests and agents ---- */
static int kind_named(const char *s) { static const char *const N[KIND_N] = { "deer", "sheep", "cow", "horse", "wolf", "rabbit", "gull", "crow", "duck", "fish" }; for (int i = 0; i < KIND_N; i++) if (!strcmp(s, N[i])) return i; return arc_clampi(atoi(s), 0, KIND_N - 1); }
static bool command(const char *name, int argc, const char **argv) {
    float a = argc > 0 ? (float)atof(argv[0]) : 0, b = argc > 1 ? (float)atof(argv[1]) : 0;
    if (!strcmp(name, "tp")) { G.aboard = false; G.pos = arc_v3_make(a, floor_at(a, b, ground(a, b) + 3), b); G.was = G.pos; G.ground = true; return true; }
    if (!strcmp(name, "look")) { G.yaw = a * ARC_PI / 180; G.pitch = b * ARC_PI / 180; return true; }
    if (!strcmp(name, "lens")) { G.lens_fixed = a > 0; G.lens = G.was_lens = a > 0 ? 1.0f : 0.0f; if (b >= 1) G.zoom = G.was_zoom = arc_clampf(b, 1, 6); return true; }
    if (!strcmp(name, "snap")) { if (!G.album) { G.lens = 1; take_picture(); } return true; }
    if (!strcmp(name, "third")) { G.third = a > 0; G.third_k = G.was_third = G.third ? 1.0f : 0.0f; return true; }
    if (!strcmp(name, "album")) { G.album = a > 0; return true; }
    if (!strcmp(name, "hour")) { G.hour = fmodf(a, 24); return true; }
    if (!strcmp(name, "weather")) { arc_weather_change(&G.sky, (arc_weather_kind)arc_clampi((int)a, 0, ARC_WEATHER_COUNT - 1), b); G.weather_t = 1e6f; return true; }
    if (!strcmp(name, "board")) { G.aboard = true; G.pos = G.was = arc_v3_make(G.boat.pos.x, 0, G.boat.pos.z); G.yaw = G.boat.yaw; return true; }
    if (!strcmp(name, "boat_at")) { G.boat.pos = G.boat.was = arc_v3_make(a, 0, b); if (argc > 2) G.boat.yaw = G.boat.was_yaw = (float)atof(argv[2]) * ARC_PI / 180; G.boat.speed = 0; return true; }
    if (!strcmp(name, "near") && argc) {   /* near KIND DISTANCE: stand where the camera gets the best picture of one from there */
        int k = kind_named(argv[0]), top = -1, tries = 0; float far_ = argc > 1 ? b : 6, lens = G.lens; arc_animal q; arc_v3 at = G.pos; float yaw = G.yaw, pitch = G.pitch; bool sea_ = false; G.lens = 1;
        for (int i = 0; i < arc_fauna_count(animals) && tries < 6 && top < 3; i++) {
            if (!arc_fauna_animal(animals, i, &q) || (int)q.kind != k) continue;
            tries++; for (int t = 0; t < 24 && top < 3; t++) {
                float an = (float)t * ARC_TAU / 24 + 3.4f, x = q.pos.x + arc_sinf(an) * far_, z = q.pos.z + arc_cosf(an) * far_; bool wet = !standable(x, z); if (wet && ground(x, z) > -WADE) continue;
                G.aboard = wet; G.pos = arc_v3_make(x, wet ? 0 : ground(x, z), z); if (wet) { G.boat.pos = G.boat.was = G.pos; G.boat.speed = 0; }
                arc_v3 e = eye_pos(G.pos, G.eye), d = arc_v3_sub(arc_v3_make(q.pos.x, q.pos.y + (k <= ARC_ANIMAL_RABBIT ? q.height * 0.6f : 0.1f), q.pos.z), e); G.yaw = arc_atan2f(d.x, d.z); G.pitch = arc_atan2f(d.y, arc_sqrtf(d.x * d.x + d.z * d.z)); if (wet) G.boat.yaw = G.boat.was_yaw = G.yaw;
                int n, s = judge(&n) == k ? n : 0; if (s > top) { top = s; at = G.pos; yaw = G.yaw; pitch = G.pitch; sea_ = wet; }
            }
        }
        G.pos = G.was = at; G.yaw = yaw; G.pitch = pitch; G.lens = lens; G.aboard = sea_; if (sea_) { G.boat.pos = G.boat.was = at; G.boat.yaw = G.boat.was_yaw = yaw; }
        return true;
    }
    if (!strcmp(name, "restart")) { reset(); album_clear(); return true; }
    if (!strcmp(name, "again")) { reset(); album_load(); return true; }   /* as if started anew */
    return false;
}
static void dump(arc_json *j) {
    static const char *const MENU[3] = { "none", "pause", "options" }; int s = 0, per[KIND_N] = { 0 }; arc_animal a; for (int i = 0; i < KIND_N; i++) s += G.stars[i]; for (int i = 0; i < arc_fauna_count(animals); i++) if (arc_fauna_animal(animals, i, &a)) per[a.kind]++;
    arc_json_num_k(j, "x", G.pos.x); arc_json_num_k(j, "y", G.pos.y); arc_json_num_k(j, "z", G.pos.z); arc_json_num_k(j, "ground", ground(G.pos.x, G.pos.z)); arc_json_num_k(j, "yaw_deg", G.yaw * 180 / ARC_PI); arc_json_bool_k(j, "aboard", G.aboard); arc_json_bool_k(j, "swim", G.swim); arc_json_bool_k(j, "third", G.third); arc_json_int_k(j, "wake", arc_wake_points(wake)); arc_json_int_k(j, "spray", arc_particle_count()); arc_json_bool_k(j, "album", G.album); arc_json_str_k(j, "menu", MENU[G.menu]);
    arc_json_num_k(j, "boat_x", G.boat.pos.x); arc_json_num_k(j, "boat_z", G.boat.pos.z); arc_json_num_k(j, "boat_speed", G.boat.speed); arc_json_num_k(j, "boat_depth", -ground(G.boat.pos.x, G.boat.pos.z)); arc_json_int_k(j, "found", G.found); arc_json_int_k(j, "stars", s); arc_json_int_k(j, "pictures", G.pictures); arc_json_bool_k(j, "done", G.done);
    arc_json_num_k(j, "hour", G.hour); arc_json_num_k(j, "swell", sea.swell); arc_json_int_k(j, "animals", arc_fauna_count(animals)); int kinds = 0; for (int i = 0; i < KIND_N; i++) kinds += per[i] > 0; arc_json_int_k(j, "kinds", kinds); arc_json_str_k(j, "in_view", G.in_view >= 0 ? KINDS[G.in_view].name : ""); arc_json_int_k(j, "in_view_stars", G.in_view >= 0 ? G.in_view_stars : 0);
    arc_json_obj_k(j, "album_stars"); for (int i = 0; i < KIND_N; i++) arc_json_int_k(j, KINDS[i].name, G.stars[i]); arc_json_end(j);
}
static size_t save_state(void *buf, size_t cap) { size_t n = sizeof G + sizeof rng, f = arc_fauna_save(animals, NULL, 0); if (buf && cap >= n + f) { memcpy(buf, &G, sizeof G); memcpy((char *)buf + sizeof G, &rng, sizeof rng); arc_fauna_save(animals, (char *)buf + n, f); } return n + f; }
static bool load_state(const void *buf, size_t size) { size_t n = sizeof G + sizeof rng; if (size != n + arc_fauna_save(animals, NULL, 0)) return false; memcpy(&G, buf, sizeof G); memcpy(&rng, (const char *)buf + sizeof G, sizeof rng); return arc_fauna_load(animals, (const char *)buf + n, size - n); }
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "{title}", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command, .save_state = save_state, .load_state = load_state, .physical_keys = true,
                      .command_list = "tp X Z|look YAW PITCH|near KIND DISTANCE|lens 0..1 ZOOM|snap|third 0..1|album 0..1|board|boat_at X Z YAW|hour H|weather 0..6 SECONDS|restart|again" };
}
