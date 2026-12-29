/* {title} - a first-person arena shooter: Scrap Yard (ARC template "fps").
 *
 * Click to grab the mouse (ESC lets go). WASD moves, the mouse looks, left button fires, R reloads, SHIFT sprints,
 * SPACE jumps. Waves of scrap robots come out of the yard's corners: walkers (they find their way round the cover
 * on a navmesh, stop, wind up and fire slow plasma you can dodge, and punch up close) and drones (fast, fragile,
 * they dive in and zap). Head shots on walkers do 2.5x damage. Red barrels blow up when shot, hurting everything
 * near them (you too) and setting off other barrels. Health and ammo packs come back 15 seconds after you take
 * them. Gamepad: left stick moves, right stick looks, RT fires, X reloads, A jumps. Alt+Enter or F11: full screen.
 *
 * Where things are:
 *   MAP              the yard, one character per 2x2 cell: # wall, C crates, B barrel, S spawn pad, P start,
 *                    H health, A ammo, L a wall with a lamp on it. The navmesh, the shots' walls, the drawing
 *                    and the baked light all come from it.
 *   Game G           all game state in fixed pools, nav agents included: no allocation while playing, and
 *                    save_state/load_state copy it whole with ARC's shots (rewind, seek and the timeline work).
 *   tick()           look, move, jump, fire and reload (tick_player); enemies (tick_enemies); what shots hit
 *                    (tick_hits); barrels, pickups and waves. draw() only draws.
 *   shots            ARC's arc_shot_fire: your blaster is hitscan from the muzzle to where the crosshair points;
 *                    walker plasma is a slow projectile. Targets (bodies, heads, drones, barrels, you) are set each
 *                    tick; the walls come from MAP through blocks().
 *   light            a low sun, wall lamps (add_lamps) and light that bounces off the level (light_grid, baked once from
 *                    draw_level at the start), and dusty air they shine through (arc_set_haze): see NOTES.md, "Light".
 *   power-ups        POWERS: triple shot, blast rounds, rapid fire and rail gun for a while (they stack), damage and
 *                    magazine upgrades for the run. Dropped by every DROP_EVERY-th kill; an upgrade falls after each wave.
 *   juice            gun bob, sway, kick and flying cases; recoil, a lean, a landing dip and a field of view kick on
 *                    the view; hit markers, damage numbers and combo scores (add_pop); lights and shock rings
 *                    (add_flash); a held breath on big hits (hit_stop); colour fringes when hurt; dust in the air.
 *   menu             ESC or START: resume, options (kept between runs), restart, quit. See "options" and tick_menu.
 *   lights out       every fourth wave (G.dark): eyes in the dark, and night vision to find. That and the hurt look are full-screen
 *                    shaders, text files in assets/shaders (0.10.58).
 *   HUD              draw_hud: sizes are for a 720-line window and grow with it; the font is Chakra Petch (OFL).
 *   assets/          models, sounds and music made with Ludo (ludo.ai) and imported with tools/arc_import.py.
 *                    The walker is a rigged model with idle / walk / shoot / punch / hit / death clips.
 *   dump()           phase, wave, score, health, ammo, position, view, counts, accuracy, and every enemy.
 *   command()        agent commands: look YAW [PITCH], fire, reload_gun, tp X Z, spawn_at X Z [walker|drone],
 *                    barrel X Z, wave N, clear, health N, ammo MAG [RESERVE], power KIND, drop KIND X Z [HEIGHT],
 *                    freeze, god, restart. KIND: triple blast rapid rail damage mag.
 *   arc_var          tunables: speed, sensitivity, fov, damage, fire_rate, enemy_speed, haze, rumble (0 = off), taa, relief.
 * Grow it: more guns (a row in a table like KINDS, switched with 1-3), a level per wave (MAP strings), doors,
 * a minimap from MAP, online co-op (docs/MULTIPLAYER.md).
 */
#include "arc.h"
#include <string.h>
#include <stdlib.h>

#define CELL 2.0f            /* each MAP character is CELL x CELL world units */
#define MW 20
#define MH 20
#ifdef __EMSCRIPTEN__
#define LIGHT_BAKE_MS 6     /* the web has one thread: bake the bounced light a little each frame (3 to 4 s) */
#else
#define LIGHT_BAKE_MS 0     /* at once, on every core */
#endif
#define EYE 1.6f             /* eye height when standing */
#define RADIUS 0.35f         /* the player's size against walls */
#define MAG 12               /* shots a magazine holds, before the MAGAZINE + upgrades */
#define MAX_RESERVE 96
#define MAX_ENEMIES 32
#define MAX_BARRELS 16
#define MAX_PICKUPS 8
#define MAX_SPAWNS 8
#define MAX_DROPS 8
#define MAX_POPS 24
#define MAX_FLASHES 12
#define COMBO_TICKS 180      /* a kill keeps the combo going this long */
static const char *MAP[MH] = {
    "####L##########L####",
    "#S.......##.......S#",
    "#...H....##....A...#",
    "#..CC..........CC..#",
    "#..C...........C...#",
    "#.......#LL#.......#",
    "#..##...B..B...##..#",
    "#..#....C..C....#..#",
    "#.....B......B.....#",
    "LS.......P........SL",
    "#..................#",
    "#.....B......B.....#",
    "#..#....C..C....#..#",
    "#..##..........##..#",
    "#.......#LL#.......#",
    "#..C...........C...#",
    "#..CC..........CC..#",
    "#...A....##....H...#",
    "#S.......##.......S#",
    "####L##########L####",
};
enum { PHASE_PLAY, PHASE_BETWEEN, PHASE_DYING, PHASE_OVER };
enum { MENU_NONE, MENU_PAUSE, MENU_OPTIONS };
enum { E_WALKER, E_DRONE, E_KINDS };
enum { PK_HEALTH, PK_AMMO };
/* power-ups. Night vision falls only in the dark waves (dark_wave). The first four change the blaster for a while (they stack: triple + blast is chaos), the last two are upgrades
   for the rest of the run. Dropped by every DROP_EVERY-th kill, and one upgrade falls from the sky after each wave.
   Add one: a row here, and its effect in fire(), shot_damage() or tick_hits() */
enum { PW_TRIPLE, PW_BLAST, PW_RAPID, PW_RAIL, PW_NIGHT, PW_TIMED, PW_DAMAGE = PW_TIMED, PW_MAG, PW_KINDS };
static const struct { const char *name, *title; uint32_t rgb; int ticks, max; } POWERS[PW_KINDS] = {
    { "triple", "TRIPLE SHOT",  0x50C8FF, 900, 0 },   /* three shots in a fan */
    { "blast",  "BLAST ROUNDS", 0xFF7A28, 720, 0 },   /* every shot explodes */
    { "rapid",  "RAPID FIRE",   0xFFE050, 720, 0 },   /* more than twice the fire rate */
    { "rail",   "RAIL GUN",     0x60FFC8, 720, 0 },   /* three times the damage, through every robot in line; slower */
    { "night",  "NIGHT VISION", 0x70FF90, 1500, 0 },  /* see in the dark: assets/shaders/night.arcshader */
    { "damage", "DAMAGE +25%",  0xFF5070, 0,   6 },
    { "mag",    "MAGAZINE +6",  0xB890FF, 0,   4 },
};
#define DROP_EVERY 4
#define DARK_EVERY 4         /* every fourth wave the power fails: only eyes, shots and drops give light */
/* each enemy kind: hit points, speed (x enemy_speed), score, nav radius */
static const struct { const char *name; int hp; float speed; int score; float radius; } KINDS[E_KINDS] = {
    { "walker", 60, 2.2f, 100, 0.45f },
    { "drone",  20, 4.4f,  50, 0.40f },
};
/* target ids for ARC's shots: the player is 1; enemy i's body 100 + i, its head 200 + i; barrel i 400 + i */
enum { T_PLAYER = 1, T_BODY = 100, T_HEAD = 200, T_BARREL = 400 };
enum { L_ENEMY = 1, L_BARREL = 2, L_PLAYER = 4 };   /* target layers: what each kind of shot can hit */
enum { U_BLASTER = 1, U_PLASMA = 2, U_BLAST = 3 };  /* the shot's user field: whose shot it is (U_BLAST: yours, and it explodes) */

typedef struct {
    bool on; int kind, hp;
    arc_nav_agent nav;        /* walkers and drones both path round the walls (drones fly above it) */
    float yaw, fly;           /* facing; drones: height above the floor */
    int age;                  /* ticks since spawning: it pops in and holds still for the first 30 */
    int flash, cool, windup;  /* hit flash; ticks until it may attack; >0 winding up an attack (counts down) */
    int melee;                /* the windup is a punch (walkers) */
    int dying;                /* >0: playing its death, then gone */
    int repath;               /* ticks until it asks the navmesh again */
    float anim_t, attack_t, hit_t, death_t;   /* animation clocks (presentation, kept so rewinds look the same) */
} Enemy;
typedef struct { bool on; int fuse; arc_v3 p; } Barrel;
typedef struct { int kind; int respawn; arc_v3 p; } Pickup;   /* respawn 0 = there to take */
typedef struct { bool on; int kind, life; arc_v3 p; float y, vy; } Drop;   /* a power-up: falls, bobs, blinks, goes */
typedef struct { int t, life; arc_v3 p; float px; uint32_t rgb; char text[28]; } Pop;   /* floating text (damage, score) */
typedef struct { int t, life; arc_v3 p; uint32_t rgb; float light, range, ring; } Flash;   /* a light that dies away, and a ring on the floor */
typedef struct {
    int phase, wave, score, best, kills, headshots, shots, hits;
    int health, mag, reserve, reload;                 /* reload: ticks left (0 = not reloading) */
    arc_v3 pos; float vy; bool on_ground;             /* pos is the feet */
    float yaw, pitch;                                 /* yaw 0 looks along +z; pitch > 0 looks up */
    int cooldown, between, dying, to_spawn, spawn_timer, spawn_next;
    float kick, kick_rot;                             /* recoil: view pitch and gun kick, both decay */
    float bob_t, bob_w, sway_x, sway_y, retract;      /* gun bob clock and weight; sway from looking; pull back near walls */
    int hurt_flash, hit_marker, kill_marker, muzzle, banner;
    float hurt_dir; int hurt_dir_t;                   /* where the last hit came from (world yaw) */
    bool captured, god, freeze;
    int menu, sure; float menu_t; bool hold_fire;     /* the menu that is open (the game stands still); 1 + the button that asks "sure?"; 0..1 the blur behind it; the click that closed it isn't a shot */
    float shown_score;
    int power[PW_TIMED];                              /* ticks left of each timed power-up */
    int dmg_up, mag_up, supply;                       /* upgrades taken; which one the next supply drop is */
    int combo, combo_t, best_combo, wave_kills;
    int hit_stop, got, got_t;                         /* robots hold still for a moment after a big hit; the power-up just taken */
    float punch, roll, dip, hurt_fx, hp_shown;        /* view: field of view kick, lean, landing; screen fringes; the health bar catching up */
    float dark, goggles;                              /* 0 lit .. 1 lights out; night vision opening and closing, 0 .. 1 */
    Drop d[MAX_DROPS]; Pop pop[MAX_POPS]; Flash fl[MAX_FLASHES];
    Enemy e[MAX_ENEMIES];
    Barrel b[MAX_BARRELS];
    Pickup k[MAX_PICKUPS]; int npickups;
    arc_v3 spawns[MAX_SPAWNS]; int nspawns;
} Game;
static Game G;

static float *SPEED, *SENS, *FOV, *DAMAGE, *FIRE_RATE, *ENEMY_SPEED, *HAZE, *RUMBLE, *TAA;
static float v_speed, v_sens, v_fov, v_damage, v_rate, v_espeed, v_haze, v_rumble, v_taa;
static arc_mesh m_floor, m_wall, m_crate, m_barrel, m_walker, m_drone, m_gun, m_pickup[2], m_ball, m_hood, m_cage;
static arc_anim a_walker; static int clip_idle = -1, clip_walk = -1, clip_shoot = -1, clip_punch = -1, clip_hit = -1, clip_death = -1;
static arc_sound s_shot, s_hit, s_boom, s_hurt, s_pickup, s_reload, s_plasma, s_wave, s_empty, s_power, s_combo, s_rail, s_beat, s_blast, s_fail;
static arc_music music;
static arc_cam_rig rig;
static arc_navmesh NAV;
static arc_font font;
static int fx_sparks, fx_plasma_hit;
static arc_light_grid light_grid; static bool light_baked;
static arc_shader sh_night, sh_hurt, sh_pause;
static float opt_shake = 1; static bool opt_invert;   /* options that aren't tunables: see "options" */

/* ---- particles (described once; ARC moves them with its own generator, so replays stay exact) ---- */
static const arc_fx FX_SPARKS = { .life = 0.3f, .life_var = 0.1f, .speed = 5, .speed_var = 2, .spread = 1.1f, .size = 0.05f,
                                  .color = 0xFFF0C0, .color_end = 0xFF6010, .glow = 2, .additive = true, .stretch = 0.03f,
                                  .gravity = { 0, -12, 0 }, .burst = 10 };
static const arc_fx FX_PLASMA = { .life = 0.4f, .speed = 3, .speed_var = 2, .spread = 3.14159f, .size = 0.2f, .size_end = 0.02f,
                                  .color = 0xFF60FF, .color_end = 0x6020FF, .glow = 2.5f, .additive = true, .burst = 16 };
static const arc_fx FX_MUZZLE = { .life = 0.08f, .speed = 3, .speed_var = 2, .spread = 0.5f, .size = 0.08f, .size_end = 0.01f,
                                  .color = 0xFFE0A0, .color_end = 0xFF7020, .glow = 3, .additive = true, .burst = 6 };
static const arc_fx FX_FIRE = { .life = 0.5f, .life_var = 0.15f, .speed = 5, .speed_var = 2, .spread = 3.14159f, .radius = 0.3f,
                                .size = 0.9f, .size_end = 0.1f, .color = 0xFFE080, .color_end = 0xFF3010, .glow = 2.5f,
                                .additive = true, .drag = 3, .burst = 30 };
static const arc_fx FX_SMOKE = { .life = 1.4f, .life_var = 0.3f, .speed = 1.5f, .spread = 3.14159f, .radius = 0.4f, .size = 0.7f,
                                 .size_end = 2.0f, .color = 0x383838, .alpha = 0.6f, .gravity = { 0, 1.4f, 0 }, .drag = 1.5f,
                                 .soft = 0.3f, .burst = 12 };
static const arc_fx FX_BOUNCE = { .life = 0.3f, .speed = 3, .spread = 0.8f, .size = 0.05f, .color = 0xFFC060, .glow = 1.5f,
                                  .additive = true, .burst = 3 };
static const arc_fx FX_DEBRIS = { .life = 1.2f, .life_var = 0.4f, .speed = 6, .speed_var = 3, .spread = 1.1f, .size = 0.1f,
                                  .color = 0x5A4030, .gravity = { 0, -18, 0 }, .bounce = 0.4f, .spin = 8, .spin_var = 6,
                                  .on_bounce = &FX_BOUNCE, .burst = 12 };
static const arc_fx FX_SPAWN = { .life = 0.6f, .speed = 3, .spread = 3.14159f, .size = 0.15f, .size_end = 0.02f, .color = 0xFF8020,
                                 .glow = 2, .additive = true, .gravity = { 0, 3, 0 }, .burst = 18 };
static const arc_fx FX_PICK = { .life = 0.6f, .speed = 4, .spread = 3.14159f, .size = 0.12f, .size_end = 0.02f, .color = 0x60FF90,
                                .glow = 2.5f, .additive = true, .drag = 2, .burst = 24 };

static const arc_fx FX_CASE = { .life = 1.1f, .life_var = 0.2f, .speed = 2.2f, .speed_var = 0.5f, .spread = 0.35f, .size = 0.035f,
                                .color = 0xE8B048, .gravity = { 0, -14, 0 }, .bounce = 0.45f, .spin = 14, .spin_var = 8, .burst = 1 };
static const arc_fx FX_DUST = { .life = 5, .life_var = 1, .speed = 0.15f, .speed_var = 0.1f, .spread = 3.14159f, .radius = 7, .size = 0.022f,
                                .color = 0xFFC890, .alpha = 0.55f, .glow = 0.6f, .additive = true, .burst = 1 };
static const arc_fx FX_EMBER = { .life = 0.8f, .life_var = 0.3f, .speed = 0.5f, .speed_var = 0.3f, .spread = 1.2f, .radius = 0.35f, .size = 0.05f,
                                 .size_end = 0.01f, .color = 0xFFFFFF, .glow = 2, .additive = true, .gravity = { 0, 1.5f, 0 }, .burst = 1 };

/* ---- the map ---- */
static char cell_at(int x, int z) { return x < 0 || z < 0 || x >= MW || z >= MH ? '#' : MAP[z][x]; }
static bool is_wall(char c) { return c == '#' || c == 'L'; }   /* L: a wall with a lamp on each side that faces open ground */
static bool solid(char c) { return is_wall(c) || c == 'C'; }
static bool blocks(int x, int z, void *user) { (void)user; return solid(cell_at(x, z)); }   /* for shots and the camera */
static bool walkable(uint8_t v) { return v == 0; }
static arc_v3 cell_centre(int x, int z) { return arc_v3_make(((float)x + 0.5f) * CELL, 0, ((float)z + 0.5f) * CELL); }
static bool wall_at(float x, float z) { return blocks((int)floorf(x / CELL), (int)floorf(z / CELL), NULL); }

/* ---- small helpers ---- */
static uint32_t mix_rgb(uint32_t a, uint32_t b, float t) {
    uint32_t c = 0; for (int k = 0; k < 24; k += 8) c |= (uint32_t)(arc_lerpf((float)((a >> k) & 255), (float)((b >> k) & 255), t) + 0.5f) << k;
    return c;
}
static arc_v3 fwd_flat(float yaw) { return arc_v3_make(arc_sinf(yaw), 0, arc_cosf(yaw)); }
static arc_v3 right_of(float yaw) { return arc_v3_make(-arc_cosf(yaw), 0, arc_sinf(yaw)); }
static arc_v3 view_dir(void) {
    float c = arc_cosf(G.pitch + G.kick);
    return arc_v3_make(arc_sinf(G.yaw) * c, arc_sinf(G.pitch + G.kick), arc_cosf(G.yaw) * c);
}
static arc_v3 eye_pos(void) {
    float y = G.phase == PHASE_DYING || G.phase == PHASE_OVER ? arc_lerpf(0.35f, EYE, (float)G.dying / 90.0f) : EYE;
    float bob = arc_sinf(G.bob_t * 2) * 0.05f * G.bob_w;
    return arc_v3_make(G.pos.x, G.pos.y + y + bob - G.dip, G.pos.z);
}
static arc_v3 enemy_centre(const Enemy *e) { return arc_v3_make(e->nav.pos.x, e->kind == E_DRONE ? e->fly : 1.0f, e->nav.pos.z); }
static void play_at(arc_sound s, float vol, arc_v3 p) {   /* panned and quieter with distance, at a varied pitch */
    arc_v3 d = arc_v3_sub(p, G.pos); float dist = arc_v3_len(d);
    float pan = dist > 0.01f ? arc_clampf(arc_v3_dot(d, right_of(G.yaw)) / dist, -1, 1) * 0.7f : 0;
    arc_play_var(s, vol / (1.0f + dist * 0.08f), pan, 0.08f);
}
static void rumble(float heavy, float light, float seconds) { arc_pad_rumble(-1, heavy, light, seconds); }   /* the pad in use; nothing on keyboard and mouse */
static void shake(float amount) { if (opt_shake > 0) arc_cam_rig_shake(&rig, amount * opt_shake); }
static int mag_size(void) { return MAG + 6 * G.mag_up; }
static int shot_damage(void) { return (int)(*DAMAGE * (1.0f + 0.25f * (float)G.dmg_up) * (G.power[PW_RAIL] > 0 ? 3.0f : 1.0f) + 0.5f); }
static void add_pop(arc_v3 p, uint32_t rgb, float px, const char *text) {   /* the oldest makes room */
    Pop *q = &G.pop[0];
    for (int i = 0; i < MAX_POPS; i++) { if (G.pop[i].life == 0) { q = &G.pop[i]; break; } if (G.pop[i].t > q->t) q = &G.pop[i]; }
    p.y += 0.24f * (float)((q - G.pop) % 3);   /* so two at once don't cover each other */
    *q = (Pop){ 0, 55, p, px, rgb, "" };
    size_t n = strlen(text); if (n > sizeof q->text - 1) n = sizeof q->text - 1;
    memcpy(q->text, text, n); q->text[n] = 0;
}
static void add_flash(arc_v3 p, uint32_t rgb, float light, float range, float ring, int life) {
    Flash *q = &G.fl[0];
    for (int i = 0; i < MAX_FLASHES; i++) { if (G.fl[i].life == 0) { q = &G.fl[i]; break; } if (G.fl[i].t > q->t) q = &G.fl[i]; }
    *q = (Flash){ 0, life, p, rgb, light, range, ring };
}
static bool los(arc_v3 a, arc_v3 b) {   /* the walls only (the shots' grid; the mask leaves every target out) */
    arc_v3 d = arc_v3_sub(b, a); float L = arc_v3_len(d); if (L < 1e-4f) return true;
    arc_shot_desc s; memset(&s, 0, sizeof s); s.from = a; s.dir = d; s.range = L; s.mask = 0x80000000u;
    return !arc_shot_cast(&s, NULL);
}
static int count_kind(int kind) { int n = 0; for (int i = 0; i < MAX_ENEMIES; i++) n += G.e[i].on && !G.e[i].dying && (kind < 0 || G.e[i].kind == kind); return n; }
static int count_drops(void) { int n = 0; for (int i = 0; i < MAX_DROPS; i++) n += G.d[i].on; return n; }
static int count_barrels(void) { int n = 0; for (int i = 0; i < MAX_BARRELS; i++) n += G.b[i].on; return n; }
static int count_pickups(void) { int n = 0; for (int i = 0; i < G.npickups; i++) n += G.k[i].respawn == 0; return n; }

/* ---- power-ups ---- */
static void add_drop(int kind, arc_v3 p, float height) {
    for (int i = 0; i < MAX_DROPS; i++) if (!G.d[i].on) {
        p.y = 0; G.d[i] = (Drop){ true, kind, kind < PW_TIMED ? 1200 : 3600, p, height, height > 3 ? 0 : 5.0f }; return;
    }
}
static void take_power(int kind) {
    if (kind < PW_TIMED) G.power[kind] = POWERS[kind].ticks;
    else if (kind == PW_DAMAGE) { if (G.dmg_up < POWERS[kind].max) G.dmg_up++; }
    else { if (G.mag_up < POWERS[kind].max) G.mag_up++; }
    if (kind == PW_MAG || kind == PW_RAPID) { G.mag = mag_size(); G.reload = 0; }   /* and a full magazine to enjoy it with */
    G.got = kind; G.got_t = 110; G.punch += 7;
    arc_v3 c = arc_v3_add(G.pos, arc_v3_make(0, 0.8f, 0));
    arc_fx fx = FX_PICK; fx.color = POWERS[kind].rgb; fx.color_end = POWERS[kind].rgb; arc_fx_burst(&fx, c, arc_v3_make(0, 1, 0), 40);
    add_flash(c, POWERS[kind].rgb, 5, 9, 7, 28); rumble(0.2f, 0.6f, 0.3f);
    arc_play(s_power, 0.55f, 0);
    arc_event("power", "\"kind\":\"%s\"", POWERS[kind].name);
}
static void tick_drops(float dt) {
    for (int i = 0; i < PW_TIMED; i++) if (G.power[i] > 0 && G.phase == PHASE_PLAY) G.power[i]--;   /* (the clock stops between waves) */
    for (int i = 0; i < MAX_DROPS; i++) if (G.d[i].on) {
        Drop *d = &G.d[i];
        if (d->y > 0 || d->vy > 0) {
            d->vy -= 14.0f * dt; if (d->vy < -9) d->vy = -9;
            d->y += d->vy * dt;
            if (d->y <= 0) {
                bool hard = d->vy < -7; d->y = 0; d->vy = 0;
                if (hard) { add_flash(arc_v3_add(d->p, arc_v3_make(0, 0.6f, 0)), POWERS[d->kind].rgb, 4, 9, 6, 24); arc_fx_burst(&FX_SMOKE, d->p, arc_v3_make(0, 1, 0), 8); play_at(s_blast, 0.5f, d->p); shake(0.2f); }
            }
        }
        if (d->life % 6 == 0) { arc_fx fx = FX_EMBER; fx.color = fx.color_end = POWERS[d->kind].rgb; arc_fx_burst(&fx, arc_v3_add(d->p, arc_v3_make(0, d->y + 0.7f, 0)), arc_v3_make(0, 1, 0), 0); }
        float dx = d->p.x - G.pos.x, dz = d->p.z - G.pos.z;
        if (d->y < 1.2f && dx * dx + dz * dz < 1.3f * 1.3f && G.phase < PHASE_DYING) { d->on = false; take_power(d->kind); continue; }
        if (--d->life <= 0) d->on = false;
    }
}

/* ---- spawning, waves, reset ---- */
static bool dark_wave(int n) { return n > 0 && n % DARK_EVERY == 0; }
static arc_v3 open_spot(float dist) {   /* clear ground in sight, as near to straight ahead as there is */
    for (float d = dist; d > 1; d -= 1) for (int i = 0; i < 12; i++) {
        arc_v3 p = arc_v3_add(G.pos, arc_v3_scale(fwd_flat(G.yaw + (float)((i + 1) / 2) * (i % 2 ? 0.52f : -0.52f)), d)); p.y = 0;
        if (!wall_at(p.x - 0.6f, p.z - 0.6f) && !wall_at(p.x + 0.6f, p.z - 0.6f) && !wall_at(p.x - 0.6f, p.z + 0.6f) && !wall_at(p.x + 0.6f, p.z + 0.6f)
            && los(eye_pos(), arc_v3_add(p, arc_v3_make(0, EYE, 0)))) return p;
    }
    return G.pos;
}
static int add_enemy(int kind, arc_v3 p, bool awake) {
    for (int i = 0; i < MAX_ENEMIES; i++) if (!G.e[i].on) {
        Enemy *e = &G.e[i]; memset(e, 0, sizeof *e);
        e->on = true; e->kind = kind; e->hp = KINDS[kind].hp; e->fly = 1.7f;
        arc_nav_agent_init(&e->nav, p, KINDS[kind].speed * arc_rand_rangef(0.9f, 1.1f), KINDS[kind].radius);
        e->cool = 60 + arc_rand_range(0, 60); e->age = awake ? 31 : 0;
        e->yaw = arc_atan2f(G.pos.x - p.x, G.pos.z - p.z);
        arc_fx_burst(&FX_SPAWN, arc_v3_add(p, arc_v3_make(0, 0.5f, 0)), arc_v3_make(0, 1, 0), 0);
        return i;
    }
    return -1;
}
static void spawn_one(void) {
    int kind = G.spawn_next++ % 3 == 1 ? E_DRONE : E_WALKER;   /* walker, drone, walker, walker, drone ... */
    if (G.wave >= 3 && G.spawn_next % 4 == 0) kind = E_DRONE;
    /* the spawn pad furthest from the player that isn't crowded */
    int best = 0; float bd = -1;
    for (int s = 0; s < G.nspawns; s++) {
        float d = arc_v3_len(arc_v3_sub(G.spawns[s], G.pos)) + arc_rand_rangef(0, 6);
        if (d > bd) { bd = d; best = s; }
    }
    add_enemy(kind, G.spawns[best], false);
}
static void start_wave(int n) {
    G.wave = n; G.phase = PHASE_PLAY; G.banner = 0; G.wave_kills = 0;
    G.to_spawn = 3 + 2 * n; if (G.to_spawn > 24) G.to_spawn = 24;
    G.spawn_timer = 30; G.spawn_next = 0;
    arc_play(s_wave, 0.5f, 0);
    if (dark_wave(n)) { arc_play(s_fail, 0.8f, 0); add_drop(PW_NIGHT, open_spot(5), 16); }   /* the goggles, where you can see them come down */
    arc_event("wave", "\"wave\":%d", n);
}
static void place_from_map(void) {
    G.npickups = G.nspawns = 0; int nb = 0;
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) {
        char c = MAP[z][x]; arc_v3 p = cell_centre(x, z);
        if (c == 'P') { G.pos = p; G.yaw = 3.14159265f; }
        if (c == 'S' && G.nspawns < MAX_SPAWNS) G.spawns[G.nspawns++] = p;
        if ((c == 'H' || c == 'A') && G.npickups < MAX_PICKUPS) G.k[G.npickups++] = (Pickup){ c == 'H' ? PK_HEALTH : PK_AMMO, 0, p };
        if (c == 'B' && nb < MAX_BARRELS) G.b[nb++] = (Barrel){ true, 0, p };
    }
}
static void reset(void) {
    int best = G.best; bool captured = G.captured;
    memset(&G, 0, sizeof G); G.best = best; G.captured = captured;
    G.health = 100; G.hp_shown = 100; G.mag = MAG; G.reserve = 48; G.on_ground = true;
    place_from_map();
    arc_shots_clear();
    arc_cam_rig_snap(&rig);
    start_wave(1);
}

/* ---- firing ---- */
static void set_targets(void);
static arc_v3 muzzle_pos(void) {   /* where the gun's barrel ends, in the world (matches draw_gun) */
    arc_v3 f = view_dir(), r = right_of(G.yaw), u = arc_v3_cross(r, f);
    arc_v3 p = arc_v3_add(eye_pos(), arc_v3_scale(r, 0.2f));
    p = arc_v3_add(p, arc_v3_scale(u, -0.08f));
    return arc_v3_add(p, arc_v3_scale(f, 0.51f - G.retract));
}
static void start_reload(void) {
    if (G.reload > 0 || G.mag >= mag_size() || G.reserve <= 0 || G.phase >= PHASE_DYING) return;
    G.reload = 80; play_at(s_reload, 0.6f, G.pos);
}
/* one shot: to where the crosshair points (the first wall or target along the view), from the muzzle */
static void fire_bullet(arc_v3 eye, arc_v3 from, arc_v3 dir, bool blast) {
    arc_shot_desc c; memset(&c, 0, sizeof c); c.from = eye; c.dir = dir; c.range = 60; c.mask = L_ENEMY | L_BARREL; c.owner = T_PLAYER;
    arc_shot_hit h; arc_v3 aim = arc_v3_add(eye, arc_v3_scale(dir, 60));
    if (arc_shot_cast(&c, &h)) aim = h.point;
    arc_shot_desc s; memset(&s, 0, sizeof s);
    s.from = from; s.dir = arc_v3_sub(aim, from); s.range = arc_v3_len(s.dir) + 0.5f;
    s.mask = L_ENEMY | L_BARREL; s.owner = T_PLAYER; s.user = blast ? U_BLAST : U_BLASTER;
    s.tracer_rgb = blast ? 0xFF7020 : G.power[PW_TRIPLE] > 0 ? 0x60D0FF : G.power[PW_RAPID] > 0 ? 0xFFF080 : 0xFFC060;
    s.tracer_width = blast ? 0.06f : 0.035f; s.tracer_life = 0.06f;
    s.decal_size = 0.25f; s.impact_fx = fx_sparks; s.flash_light = 2.5f; s.flash_rgb = s.tracer_rgb;
    arc_shot_fire(&s);
}
/* the rail gun: through everything up to the wall */
static float off_line(arc_v3 a, arc_v3 dir, float len, arc_v3 p) {   /* how far p is from the line; far away when beyond its ends */
    float t = arc_v3_dot(arc_v3_sub(p, a), dir); if (t < 0 || t > len) return 1e9f;
    return arc_v3_len(arc_v3_sub(p, arc_v3_add(a, arc_v3_scale(dir, t))));
}
static void damage_enemy(int i, int dmg, bool head);
static void light_barrel(int i, int fuse);
static void fire_rail(arc_v3 eye, arc_v3 from, arc_v3 dir) {
    dir = arc_v3_norm(dir);
    arc_shot_desc c; memset(&c, 0, sizeof c); c.from = eye; c.dir = dir; c.range = 60; c.mask = 0x80000000u;   /* walls only */
    arc_shot_hit h; float len = arc_shot_cast(&c, &h) ? h.dist : 60; arc_v3 end = arc_v3_add(eye, arc_v3_scale(dir, len));
    bool any = false;
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.e[i].on && !G.e[i].dying) {
        const Enemy *e = &G.e[i]; arc_v3 p = e->nav.pos; bool head = false, hit;
        if (e->kind == E_WALKER) {
            head = off_line(eye, dir, len, arc_v3_add(p, arc_v3_make(0, 1.66f, 0))) < 0.26f; hit = head;
            for (float y = 0.3f; y < 1.3f; y += 0.2f) hit = hit || off_line(eye, dir, len, arc_v3_add(p, arc_v3_make(0, y, 0))) < 0.4f;
        } else hit = off_line(eye, dir, len, enemy_centre(e)) < 0.45f;
        if (!hit) continue;
        if (!any) G.hits++;
        any = true; G.hit_marker = 8; if (head) G.headshots++;
        arc_fx fx = FX_PLASMA; fx.color = 0xA0FFE0; fx.color_end = 0x20A080; arc_fx_burst(&fx, enemy_centre(e), dir, 14);
        damage_enemy(i, (int)((float)shot_damage() * (head ? 2.5f : 1.0f)), head);
    }
    for (int i = 0; i < MAX_BARRELS; i++) if (G.b[i].on && off_line(eye, dir, len, arc_v3_add(G.b[i].p, arc_v3_make(0, 0.6f, 0))) < 0.6f) light_barrel(i, 1);
    arc_shot_desc s; memset(&s, 0, sizeof s);   /* the beam, for show */
    s.from = from; s.dir = arc_v3_sub(end, from); s.range = arc_v3_len(s.dir) + 0.5f; s.mask = 0x80000000u; s.owner = T_PLAYER;
    s.tracer_rgb = 0x80FFD8; s.tracer_width = 0.045f; s.tracer_life = 0.22f; s.decal_size = 0.5f; s.impact_fx = fx_sparks; s.flash_light = 5; s.flash_rgb = 0x60FFC8;
    arc_shot_fire(&s);
}
static void fire(void) {
    if (G.cooldown > 0 || G.reload > 0 || G.phase >= PHASE_DYING) return;
    if (G.mag <= 0) { G.cooldown = 15; play_at(s_empty, 0.6f, G.pos); start_reload(); return; }
    G.mag--;
    set_targets();   /* where everything is now (a shot fired by a command lands before this tick's own update) */
    bool rail = G.power[PW_RAIL] > 0, blast = G.power[PW_BLAST] > 0, rapid = G.power[PW_RAPID] > 0;
    G.cooldown = (int)(60.0f / (*FIRE_RATE * (rapid ? 2.4f : 1.0f) * (rail ? 0.6f : 1.0f)));
    int n = G.power[PW_TRIPLE] > 0 ? 3 : 1;
    arc_v3 eye = eye_pos(), dir = view_dir(), from = muzzle_pos();
    if (!los(eye, from)) from = eye;   /* muzzle in a wall: shoot from the eye */
    for (int k = 0; k < n; k++) {
        G.shots++;
        arc_v3 d = k == 0 ? dir : arc_v3_add(dir, arc_v3_scale(right_of(G.yaw), k == 1 ? 0.07f : -0.07f));
        if (rail) fire_rail(eye, from, d); else fire_bullet(eye, from, d, blast);
    }
    G.kick += rail ? 0.05f : rapid ? 0.014f : 0.025f; G.kick_rot = rail ? 1.6f : 1; G.muzzle = 3; G.punch += rail ? 5.0f : 1.2f;
    arc_fx_burst(&FX_MUZZLE, from, dir, 0);
    arc_fx_burst(&FX_CASE, arc_v3_add(arc_v3_add(eye, arc_v3_scale(dir, 0.4f)), arc_v3_make(0, -0.15f, 0)), arc_v3_add(arc_v3_scale(right_of(G.yaw), 0.8f), arc_v3_make(0, 0.9f, 0)), 0);
    shake(rail ? 0.2f : blast ? 0.12f : 0.08f);
    rumble(rail ? 0.7f : blast ? 0.35f : 0.0f, rail ? 0.8f : rapid ? 0.25f : 0.4f, rail ? 0.28f : 0.09f);
    arc_play_var(rail ? s_rail : s_shot, 0.35f, 0, 0.06f);
    if (blast) arc_play_var(s_shot, 0.25f, 0, 0.3f);
    if (G.mag == 0) start_reload();
}
static void fire_plasma(Enemy *e, int i) {
    arc_v3 from = arc_v3_add(e->nav.pos, arc_v3_make(0, 1.25f, 0));
    from = arc_v3_add(from, arc_v3_scale(fwd_flat(e->yaw), 0.5f));
    arc_v3 to = arc_v3_add(G.pos, arc_v3_make(0, 1.1f, 0));
    arc_shot_desc s; memset(&s, 0, sizeof s);
    s.from = from; s.dir = arc_v3_sub(to, from); s.range = 30; s.speed = 11; s.radius = 0.15f;
    s.mask = L_PLAYER | L_BARREL; s.owner = T_BODY + i; s.user = U_PLASMA;
    s.tracer_rgb = 0xFF50FF; s.tracer_width = 0.11f; s.projectile_size = 0.7f; s.flash_light = 3; s.flash_rgb = 0xD040FF;
    s.decal_size = 0.5f; s.decal_argb = 0xC0401060; s.impact_fx = fx_plasma_hit;
    arc_shot_fire(&s);
    play_at(s_plasma, 0.6f, from);
}

/* ---- damage ---- */
static void keep_best(void) { if (G.score > G.best) { G.best = G.score; arc_save("best", &G.best, sizeof G.best); } }
static void hurt_player(int dmg, arc_v3 from) {
    if (G.god || G.phase >= PHASE_DYING) return;
    G.health -= dmg; G.hurt_flash = 20; G.hurt_fx = 1; shake(0.25f + 0.02f * (float)dmg);
    rumble(arc_minf(0.45f + 0.015f * (float)dmg, 1), 0.5f, 0.3f);
    G.hurt_dir = arc_atan2f(from.x - G.pos.x, from.z - G.pos.z); G.hurt_dir_t = 60;
    play_at(s_hurt, 0.7f, G.pos);
    if (G.health <= 0) {
        G.health = 0; G.phase = PHASE_DYING; G.dying = 90; G.reload = 0;
        keep_best();
        arc_event("game_over", "\"wave\":%d,\"score\":%d", G.wave, G.score);
    }
}
static void kill_enemy(Enemy *e, bool head) {
    e->dying = e->kind == E_WALKER ? 100 : 1; e->death_t = 0; arc_nav_agent_stop(&e->nav);
    G.kills++; G.kill_marker = 12;
    /* kills in quick succession multiply: x2, x3 ... x5, each a step higher */
    G.combo++; G.combo_t = COMBO_TICKS; G.wave_kills++; if (G.combo > G.best_combo) G.best_combo = G.combo;
    int mult = G.combo < 5 ? G.combo : 5;
    int pts = (KINDS[e->kind].score * G.wave + (head ? 50 * G.wave : 0)) * mult; G.score += pts;
    arc_v3 c = enemy_centre(e);
    add_pop(arc_v3_add(c, arc_v3_make(0, 0.9f, 0)), head ? 0xFF7048 : 0xFFE060, head ? 34.0f : 28.0f, head ? arc_fmt("HEADSHOT +%d", pts) : arc_fmt("+%d", pts));
    if (mult > 1) arc_play_ex(s_combo, 0.35f, 0, 1.0f + 0.12f * (float)(mult - 2), false);
    if (head || G.combo > 1) G.hit_stop = 4;
    G.punch += head ? 3.0f : 1.5f;
    add_flash(c, 0xFFA040, 4, 7, e->kind == E_DRONE ? 3.0f : 0, 14);
    if (G.kills % DROP_EVERY == 0) add_drop(dark_wave(G.wave) && G.power[PW_NIGHT] < 600 ? PW_NIGHT : arc_rand_range(0, PW_NIGHT - 1), e->nav.pos, 1.0f);   /* in the dark, first a way to see */
    arc_fx_burst(&FX_SPARKS, c, arc_v3_make(0, 1, 0), 30);
    if (e->kind == E_DRONE) {   /* drones burst at once */
        arc_fx_burst(&FX_FIRE, c, arc_v3_make(0, 1, 0), 14); arc_fx_burst(&FX_DEBRIS, c, arc_v3_make(0, 1, 0), 0);
        e->on = false;
    }
    play_at(s_boom, e->kind == E_WALKER ? 0.6f : 0.45f, c);
}
static void damage_enemy(int i, int dmg, bool head) {
    Enemy *e = &G.e[i];
    if (!e->on || e->dying) return;
    e->hp -= dmg; e->flash = 5; e->hit_t = 0.001f;
    if (e->hp > 0) add_pop(arc_v3_add(enemy_centre(e), arc_v3_make(0.25f * (float)(G.shots % 3 - 1), 0.75f, 0)), head ? 0xFFB040 : 0xFFFFFF, head ? 26.0f : 20.0f, arc_fmt("%d", dmg));
    if (e->windup > 0 && e->kind == E_WALKER && head) e->windup += 10;   /* a head shot staggers the windup */
    if (e->hp <= 0) kill_enemy(e, head); else play_at(s_hit, 0.45f, enemy_centre(e));
}
static void light_barrel(int i, int fuse) { if (G.b[i].on && G.b[i].fuse == 0) G.b[i].fuse = fuse; }
/* a blast round going off: robots within 2.4 m, nothing to you */
static void explode_shot(arc_v3 p) {
    const float R = 2.4f;
    arc_v3 back = arc_v3_sub(eye_pos(), p); float bl = arc_v3_len(back); if (bl > 0.01f) p = arc_v3_add(p, arc_v3_scale(back, arc_minf(0.15f, bl) / bl));   /* off the wall */
    arc_fx_burst(&FX_FIRE, p, arc_v3_make(0, 1, 0), 11); arc_fx_burst(&FX_SPARKS, p, arc_v3_make(0, 1, 0), 12);
    add_flash(p, 0xFF8030, 6, 8, p.y < 1.8f ? 4.5f : 0, 14);
    play_at(s_blast, 0.7f, p);
    for (int k = 0; k < MAX_ENEMIES; k++) if (G.e[k].on && !G.e[k].dying) {
        float d = arc_v3_len(arc_v3_sub(enemy_centre(&G.e[k]), p));
        if (d < R && los(p, enemy_centre(&G.e[k]))) damage_enemy(k, (int)(((float)shot_damage() + 15.0f) * (1.0f - 0.7f * d / R)), false);
    }
    for (int k = 0; k < MAX_BARRELS; k++) if (G.b[k].on && arc_v3_len(arc_v3_sub(arc_v3_add(G.b[k].p, arc_v3_make(0, 0.6f, 0)), p)) < 1.6f) light_barrel(k, 4);
}
static void explode_barrel(int i) {
    Barrel *b = &G.b[i]; b->on = false; b->fuse = 0;
    arc_v3 c = arc_v3_add(b->p, arc_v3_make(0, 0.6f, 0));
    arc_fx_burst(&FX_FIRE, c, arc_v3_make(0, 1, 0), 60); arc_fx_burst(&FX_SMOKE, c, arc_v3_make(0, 1, 0), 0);
    arc_fx_burst(&FX_DEBRIS, c, arc_v3_make(0, 1, 0), 20);
    arc_decal_add((arc_texture){ 0 }, b->p, arc_v3_make(0, 1, 0), 3.0f, 0, 0xD0101010, 0);
    play_at(s_boom, 1.0f, c);
    add_flash(c, 0xFF9040, 14, 14, 9, 26); G.hit_stop = 4;
    const float R = 4.5f;
    for (int k = 0; k < MAX_ENEMIES; k++) if (G.e[k].on && !G.e[k].dying) {
        float d = arc_v3_len(arc_v3_sub(enemy_centre(&G.e[k]), c));
        if (d < R && los(c, enemy_centre(&G.e[k]))) damage_enemy(k, (int)(120.0f * (1.0f - d / R)) + 20, false);
    }
    float dp = arc_v3_len(arc_v3_sub(arc_v3_add(G.pos, arc_v3_make(0, 1, 0)), c));
    if (dp < R && los(c, eye_pos())) hurt_player((int)(60.0f * (1.0f - dp / R)) + 5, c);
    shake(dp < 12 ? 0.9f - dp * 0.05f : 0.2f); if (dp < 16) rumble(1.0f - dp / 16.0f, 0.6f * (1.0f - dp / 16.0f), 0.55f);
    if (dp < 12) { G.punch += 8.0f * (1.0f - dp / 12.0f); G.hurt_fx = arc_maxf(G.hurt_fx, 0.7f * (1.0f - dp / 12.0f)); }
    for (int k = 0; k < MAX_BARRELS; k++) if (G.b[k].on && arc_v3_len(arc_v3_sub(G.b[k].p, b->p)) < R) light_barrel(k, 9 + k % 4);
}

/* ---- init ---- */
/* ---- options: what the menu sets, kept with arc_save. The tunables and ARC hold the values; this is only their list ---- */
typedef struct { int version, sens, fov, shake, rumble, effects, music; bool invert, haze, fullscreen, vsync; } Options;
static const Options OPTIONS_DEFAULT = { 1, 100, 75, 100, 100, 100, 100, false, true, false, true };
static int pct(float v) { return (int)(v * 100 + 0.5f); }
static Options options_now(void) {
    return (Options){ 1, pct(*SENS), (int)(*FOV + 0.5f), pct(opt_shake), pct(*RUMBLE), pct(arc_bus_volume(ARC_BUS_SFX)), pct(arc_bus_volume(ARC_BUS_MUSIC)), opt_invert, *HAZE > 0, arc_window_fullscreen(), arc_vsync() };
}
static void options_apply(const Options *o) {
    *SENS = (float)o->sens / 100; *FOV = (float)o->fov; opt_shake = (float)o->shake / 100; *RUMBLE = (float)o->rumble / 100; opt_invert = o->invert;
    arc_set_bus_volume(ARC_BUS_SFX, (float)o->effects / 100); arc_set_bus_volume(ARC_BUS_MUSIC, (float)o->music / 100);
    if (o->haze != (*HAZE > 0)) *HAZE = o->haze ? 1.0f : 0.0f;
    if (o->fullscreen != arc_window_fullscreen()) arc_window_toggle_fullscreen();
    if (o->vsync != arc_vsync()) arc_set_vsync(o->vsync);
}
static void options_save(const Options *o) { arc_save("options", o, sizeof *o); }
static void options_load(void) {
    size_t n = 0; uint8_t *d = arc_load("options", arc_frame(), &n); Options o;
    if (!d || n != sizeof o) return;
    memcpy(&o, d, sizeof o); if (o.version != 1) return;
    /* what the command line asks for goes before what was saved: --set sensitivity=2, --fullscreen, --no-vsync */
    Options now = options_now();
    if (now.sens != OPTIONS_DEFAULT.sens) o.sens = now.sens;
    if (now.fov != OPTIONS_DEFAULT.fov) o.fov = now.fov;
    if (now.rumble != OPTIONS_DEFAULT.rumble) o.rumble = now.rumble;
    if (!now.haze) o.haze = false;
    if (now.fullscreen) o.fullscreen = true;
    if (!now.vsync) o.vsync = false;
    options_apply(&o);
}

static float *RELIEF, v_relief = 1, relief_now = -1;
static void set_relief(void) {   /* the depth is a material setting, so it can change at any time */
    static arc_material wall, floor_;
    if (!wall.normal.id) {
        wall.normal = arc_texture_with_height((arc_texture){ 0 }, arc_texture_load_ex("assets/textures/wall_height.jpg", ARC_TEX_MESH), 0.05f);
        floor_.normal = arc_texture_with_height((arc_texture){ 0 }, arc_texture_load_ex("assets/textures/floor_height.jpg", ARC_TEX_MESH), 0.02f);
        wall.height_shadow = floor_.height_shadow = 0.6f;
    }
    relief_now = *RELIEF; wall.height_depth = 0.05f * relief_now; floor_.height_depth = 0.02f * relief_now;
    arc_mesh_set_material(m_wall, &wall); arc_mesh_set_material(m_floor, &floor_);
}

static void init(void) {
    arc_touch_pad_label(ARC_PAD_RT, "FIRE"); arc_touch_pad_label(ARC_PAD_X, "LOAD"); arc_touch_pad_label(ARC_PAD_A, "JUMP");   /* on a phone */
    arc_set_occlusion_culling(true);   /* 0.10.67: what the walls hide is not drawn */
    SPEED = arc_var("speed", &v_speed, 5.0f); SENS = arc_var("sensitivity", &v_sens, 1.0f);
    FOV = arc_var("fov", &v_fov, 75.0f); DAMAGE = arc_var("damage", &v_damage, 20.0f);
    FIRE_RATE = arc_var("fire_rate", &v_rate, 5.0f); ENEMY_SPEED = arc_var("enemy_speed", &v_espeed, 1.0f);
    HAZE = arc_var("haze", &v_haze, 1.0f); RUMBLE = arc_var("rumble", &v_rumble, 1.0f);   /* 0 = off */ TAA = arc_var("taa", &v_taa, 1.0f);   /* 0: fxaa instead (0.10.69) */ RELIEF = arc_var("relief", &v_relief, 1.0f);   /* 0: flat walls and floor (0.10.71) */
    m_floor = arc_mesh_plane(0xFFFFFF, 1, 0xFFFFFF); arc_mesh_set_name(m_floor, "floor");
    arc_mesh_set_texture(m_floor, arc_texture_load_ex("assets/textures/floor.jpg", ARC_TEX_MESH));
    m_wall = arc_mesh_cube(0xFFFFFF); arc_mesh_set_name(m_wall, "wall");   /* a unit cube, drawn 2 x 3 x 2 with the scrap texture */
    arc_mesh_set_texture(m_wall, arc_texture_load_ex("assets/textures/wall.jpg", ARC_TEX_MESH));
    /* 0.10.71 parallax mapping: the height pictures give the scrap walls and the cracked floor real depth. `set relief 0` = flat again */
    set_relief();
    m_crate = arc_mesh_load("assets/meshes/crate.arcm"); arc_mesh_set_name(m_crate, "crate");
    m_barrel = arc_mesh_load("assets/meshes/barrel.arcm"); arc_mesh_set_name(m_barrel, "barrel");
    m_walker = arc_mesh_load("assets/meshes/walker.arcm"); arc_mesh_set_name(m_walker, "walker");
    a_walker = arc_anim_load("assets/meshes/walker.arca");
    clip_idle = arc_anim_find(a_walker, "idle"); clip_walk = arc_anim_find(a_walker, "walk");
    clip_shoot = arc_anim_find(a_walker, "shoot"); clip_punch = arc_anim_find(a_walker, "punch");
    clip_hit = arc_anim_find(a_walker, "hit"); clip_death = arc_anim_find(a_walker, "death");
    m_drone = arc_mesh_load("assets/meshes/drone.arcm"); arc_mesh_set_name(m_drone, "drone");
    m_gun = arc_mesh_load("assets/meshes/gun.arcm"); arc_mesh_set_name(m_gun, "gun");
    m_pickup[PK_HEALTH] = arc_mesh_load("assets/meshes/health.arcm"); arc_mesh_set_name(m_pickup[PK_HEALTH], "health");
    m_pickup[PK_AMMO] = arc_mesh_load("assets/meshes/ammo.arcm"); arc_mesh_set_name(m_pickup[PK_AMMO], "ammo");
    m_hood = arc_mesh_cube(0xFFFFFF); arc_mesh_set_name(m_hood, "lamp"); arc_mesh_set_cast_shadow(m_hood, false);
    m_cage = arc_mesh_cube(0xFFFFFF); arc_mesh_set_name(m_cage, "cage"); arc_mesh_set_cast_shadow(m_cage, false);
    m_ball = arc_mesh_sphere(0xFFFFFF, 10); arc_mesh_set_name(m_ball, "glow");
    arc_mesh_set_cast_shadow(m_gun, false);
    s_shot = arc_sound_load("assets/sfx/shot.mp3"); s_hit = arc_sound_load("assets/sfx/hit.mp3");
    s_boom = arc_sound_load("assets/sfx/boom.mp3"); s_hurt = arc_sound_load("assets/sfx/hurt.mp3");
    s_pickup = arc_sound_load("assets/sfx/pickup.mp3"); s_reload = arc_sound_load("assets/sfx/reload.mp3");
    s_plasma = arc_sound_load("assets/sfx/plasma.mp3"); s_wave = arc_sound_load("assets/sfx/wave.mp3");
    s_empty = arc_sound_load("assets/sfx/empty.mp3");
    /* these come from ARC's little synth: no files */
    s_power = arc_sound_make(&(arc_sfx){ ARC_WAVE_TRIANGLE, 420, 1500, 0.01f, 0.12f, 0.35f, 0.5f, 0, 14, 0.5f });
    s_combo = arc_sound_make(&(arc_sfx){ ARC_WAVE_SQUARE, 660, 990, 0.004f, 0.05f, 0.14f, 0.3f, 0.3f, 0, 0 });
    s_rail  = arc_sound_make(&(arc_sfx){ ARC_WAVE_SAW, 1900, 90, 0.002f, 0.05f, 0.4f, 0.5f, 0, 0, 0 });
    s_beat  = arc_sound_make(&(arc_sfx){ ARC_WAVE_SINE, 72, 40, 0.01f, 0.06f, 0.16f, 0.9f, 0, 0, 0 });
    s_fail  = arc_sound_make(&(arc_sfx){ ARC_WAVE_SAW, 340, 28, 0.01f, 0.25f, 0.9f, 0.6f, 0.1f, 9, 0.6f });
    s_blast = arc_sound_make(&(arc_sfx){ ARC_WAVE_NOISE, 420, 50, 0.002f, 0.06f, 0.32f, 0.6f, 0, 0, 0 });
    sh_night = arc_shader_load("assets/shaders/night.arcshader"); sh_hurt = arc_shader_load("assets/shaders/hurt.arcshader"); sh_pause = arc_shader_load("assets/shaders/pause.arcshader");   /* the whole picture's (0.10.58) */
    options_load(); arc_ui_set_nav(true);   /* menus: mouse, keys or pad */
    font = arc_font_load("assets/fonts/chakra_sdf48.arcf");   /* Chakra Petch Bold (OFL), sharp at any size */
    music = arc_music_load("assets/music/music.opus"); arc_music_set_volume(music, 0.4f); arc_music_play(music, true);
    /* the navmesh, the shots' walls and the camera's walls all come from MAP */
    arc_grid g; arc_grid_init(&g, NULL, MW, MH);
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) arc_grid_set(&g, x, z, (uint8_t)solid(MAP[z][x]));
    NAV = arc_navmesh_create(NULL); arc_navmesh_add_grid(NAV, &g, arc_v3_make(0, 0, 0), CELL, walkable); arc_navmesh_build(NAV);
    free(g.cells);
    arc_shots_set_world((arc_cworld){ 0 }, (arc_physics){ 0 }, blocks, NULL); arc_shots_set_grid(CELL, 0, 0);
    arc_cam_rig_set_world((arc_cworld){ 0 }, (arc_physics){ 0 }, 0, blocks, NULL, CELL);
    fx_sparks = arc_shots_fx(&FX_SPARKS); fx_plasma_hit = arc_shots_fx(&FX_PLASMA);
    rig = (arc_cam_rig){ .kind = ARC_RIG_FIRST, .fov_y = *FOV * 0.0174533f, .znear = 0.05f, .zfar = 120 };
    /* light (0.10.44 to 0.10.47): added up as real light, bounced off the walls and floor, with corners that darken only in the
       shade and lamps that fade with the square of the distance */
    arc_set_linear_light(true); arc_set_real_falloff(true); arc_set_shadow_softness(0.4f);
    light_grid = arc_light_grid_create(&(arc_light_grid_desc){ .min = { 0, 0, 0 }, .max = { MW * CELL, 4, MH * CELL }, .spacing = CELL, .rays = 512, .bake_ms = LIGHT_BAKE_MS });
    arc_decal_fade_distance(25, 35);
    size_t n = 0; uint8_t *best = arc_load("best", arc_frame(), &n);
    reset();
    if (best && n == sizeof G.best) memcpy(&G.best, best, sizeof G.best);
}

/* ---- the player ---- */
static void move_axis(float *coord, float delta, bool x_axis) {   /* slide along walls, one axis at a time */
    float nx = x_axis ? *coord + delta : G.pos.x, nz = x_axis ? G.pos.z : *coord + delta;
    float sx = x_axis ? (delta > 0 ? RADIUS : -RADIUS) : 0, sz = x_axis ? 0 : (delta > 0 ? RADIUS : -RADIUS);
    for (float o = -RADIUS * 0.9f; o <= RADIUS * 0.9f + 1e-4f; o += RADIUS * 0.9f) {   /* three probes along the leading edge */
        float px = nx + sx + (x_axis ? 0 : o), pz = nz + sz + (x_axis ? o : 0);
        if (wall_at(px, pz)) return;
    }
    *coord += delta;
}
static void tick_player(float dt) {
    /* look: a click grabs the mouse (not used as a shot), ESC opens the menu and lets go; the right stick looks too */
    bool grabbed = false; float up = opt_invert ? -1.0f : 1.0f;
    if (!G.captured && arc_key_pressed(ARC_MOUSE_LEFT) && arc_touch_count() == 0) G.captured = grabbed = true;
    arc_mouse_capture(G.captured);
    if (G.captured && !grabbed) {
        arc_v2 md = arc_mouse_delta();
        G.yaw -= md.x * 0.0028f * *SENS; G.pitch -= md.y * 0.0028f * *SENS * up;
        G.sway_x = arc_clampf(G.sway_x + md.x * 0.0004f, -0.05f, 0.05f); G.sway_y = arc_clampf(G.sway_y - md.y * 0.0004f, -0.05f, 0.05f);
    }
    float rx = arc_pad_axis(ARC_AXIS_RX), ry = arc_pad_axis(ARC_AXIS_RY);
    if (fabsf(rx) > 0.15f) G.yaw -= rx * 3.0f * *SENS * dt;
    if (fabsf(ry) > 0.15f) G.pitch -= ry * 2.0f * *SENS * dt * up;
    G.yaw = arc_wrap_angle(G.yaw); G.pitch = arc_clampf(G.pitch, -1.45f, 1.45f);
    /* move */
    float ix = (arc_key_down(ARC_KEY_D) ? 1.0f : 0.0f) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0.0f) + arc_pad_axis(ARC_AXIS_LX);
    float iz = (arc_key_down(ARC_KEY_W) ? 1.0f : 0.0f) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0.0f) - arc_pad_axis(ARC_AXIS_LY);
    arc_v3 wish = arc_v3_add(arc_v3_scale(fwd_flat(G.yaw), iz), arc_v3_scale(right_of(G.yaw), ix));
    float wl = arc_v3_len(wish);
    if (wl > 1) wish = arc_v3_scale(wish, 1.0f / wl);
    bool sprint = arc_key_down(ARC_KEY_SHIFT) && iz > 0.1f && G.reload == 0;
    float sp = *SPEED * (sprint ? 1.6f : 1.0f);
    move_axis(&G.pos.x, wish.x * sp * dt, true);
    move_axis(&G.pos.z, wish.z * sp * dt, false);
    for (int i = 0; i < MAX_BARRELS; i++) if (G.b[i].on) {   /* barrels are round obstacles */
        arc_v3 d = arc_v3_sub(G.pos, G.b[i].p); d.y = 0; float l = arc_v3_len(d), rr = RADIUS + 0.45f;
        if (l < rr && l > 1e-4f) { G.pos.x = G.b[i].p.x + d.x * rr / l; G.pos.z = G.b[i].p.z + d.z * rr / l; }
    }
    /* jump and fall */
    if (G.on_ground && (arc_key_pressed(ARC_KEY_SPACE) || arc_pad_pressed(0, ARC_PAD_A))) { G.vy = 6.0f; G.on_ground = false; }
    if (!G.on_ground) {
        G.vy -= 18.0f * dt; G.pos.y += G.vy * dt;
        if (G.pos.y <= 0) { G.pos.y = 0; G.dip = arc_clampf(-G.vy * 0.018f, 0, 0.16f); G.vy = 0; G.on_ground = true; G.bob_t += 0.6f; rumble(0.25f, 0, 0.1f); }
    }
    /* gun bob, sway and pull back near walls (looks, kept in G so rewinds show the same frame) */
    G.bob_w = arc_lerpf(G.bob_w, G.on_ground && wl > 0.1f ? (sprint ? 1.6f : 1.0f) : 0.0f, 0.15f);
    G.bob_t += dt * sp * 1.6f * (wl > 0.1f ? 1.0f : 0.0f);
    G.sway_x *= 0.85f; G.sway_y *= 0.85f; G.dip *= 0.86f;
    G.roll = arc_lerpf(G.roll, -ix * (wl > 0.1f ? 0.022f : 0), 0.12f);   /* lean into a sidestep */
    if (sprint) G.punch += (7.0f - G.punch) * 0.15f;
    {
        arc_v3 e = eye_pos(); arc_v3 f = fwd_flat(G.yaw);
        arc_shot_desc s; memset(&s, 0, sizeof s); s.from = e; s.dir = f; s.range = 1.0f; s.mask = 0x80000000u;
        arc_shot_hit h; float want = arc_shot_cast(&s, &h) ? arc_clampf(1.0f - h.dist, 0, 0.45f) : 0;
        G.retract = arc_lerpf(G.retract, want, 0.3f);
    }
    /* fire and reload */
    if (G.cooldown > 0) G.cooldown--;
    if (!arc_key_down(ARC_MOUSE_LEFT)) G.hold_fire = false;
    if ((G.captured && !grabbed && !G.hold_fire && arc_key_down(ARC_MOUSE_LEFT)) || arc_pad_axis(ARC_AXIS_RT) > 0.5f) fire();
    if (arc_key_pressed(ARC_KEY_R) || arc_pad_pressed(0, ARC_PAD_X)) start_reload();
    if (G.reload > 0 && --G.reload == 0) { int room = mag_size() - G.mag, take = room < G.reserve ? room : G.reserve; G.mag += take; G.reserve -= take; }
    G.kick *= 0.82f; G.kick_rot *= 0.75f;
}

/* ---- enemies ---- */
static void face(Enemy *e, arc_v3 target, float rate) {
    float want = arc_atan2f(target.x - e->nav.pos.x, target.z - e->nav.pos.z);
    e->yaw = arc_angle_lerp(e->yaw, want, rate);
}
static void tick_walker(Enemy *e, int i, float dist, bool sees, float dt) {
    if (e->windup > 0) {   /* standing, facing the player, arm up: the shot or punch lands when it reaches 0 */
        face(e, G.pos, 0.2f); e->attack_t += dt;
        if (--e->windup == 0) {
            if (e->melee) { if (dist < 2.3f) hurt_player(15, e->nav.pos); }
            else fire_plasma(e, i);
            e->cool = e->melee ? 50 : 80 + arc_rand_range(0, 50);
        }
        return;
    }
    if (e->cool > 0) e->cool--;
    if (dist < 1.9f && e->cool <= 0) {   /* close: punch */
        e->windup = 22; e->melee = 1; e->attack_t = 0; arc_nav_agent_stop(&e->nav); return;
    }
    if (sees && dist < 16 && dist > 3 && e->cool <= 0) {   /* in sight: stop, wind up, fire */
        e->windup = 32; e->melee = 0; e->attack_t = 0; arc_nav_agent_stop(&e->nav); return;
    }
    if (--e->repath <= 0) { e->repath = 30; arc_nav_agent_goto(&e->nav, NAV, G.pos); }
    e->nav.speed = KINDS[E_WALKER].speed * *ENEMY_SPEED * (e->hit_t > 0 ? 0.3f : 1.0f);
    arc_v3 v = e->nav.vel;
    if (v.x * v.x + v.z * v.z > 0.05f) e->yaw = arc_angle_lerp(e->yaw, arc_atan2f(v.x, v.z), 0.2f);
    else if (sees) face(e, G.pos, 0.1f);
}
static void tick_drone(Enemy *e, float dist, bool sees, float dt) {
    (void)dt;
    if (e->cool > 0) e->cool--;
    if (e->cool <= 0 && sees && !e->melee) { e->melee = 1; e->repath = 0; }   /* ready: dart in */
    float want_y = e->melee ? 1.55f : 1.9f + 0.2f * arc_sinf((float)e->age * 0.08f);
    e->fly = arc_lerpf(e->fly, want_y, 0.08f);
    face(e, G.pos, 0.25f);
    if (e->melee && dist < 1.5f) {   /* zap, then back off */
        hurt_player(10, e->nav.pos); e->cool = 90 + arc_rand_range(0, 40); e->melee = 0; e->repath = 0;
        arc_fx_burst(&FX_PLASMA, enemy_centre(e), arc_v3_make(0, 1, 0), 10);
        return;
    }
    if (--e->repath <= 0) {   /* hover a few metres out on its own side; dart straight at the player when ready */
        e->repath = sees ? 12 : 30;
        arc_v3 off = arc_v3_sub(e->nav.pos, G.pos); off.y = 0; float l = arc_v3_len(off), keep = e->melee ? 0.0f : 3.2f;
        arc_v3 goal = l > 1e-3f ? arc_v3_add(G.pos, arc_v3_scale(off, keep / l)) : G.pos, q;
        arc_nav_agent_goto(&e->nav, NAV, sees && arc_navmesh_nearest(NAV, goal, 1.5f, &q) ? q : G.pos);
    }
    e->nav.speed = KINDS[E_DRONE].speed * *ENEMY_SPEED * (e->melee ? 1.4f : 1.0f);
}
static void tick_enemies(float dt) {
    arc_nav_agent agents[MAX_ENEMIES]; int map[MAX_ENEMIES], n = 0;
    arc_v3 eye = eye_pos();
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.e[i].on) {
        Enemy *e = &G.e[i]; e->age++; e->anim_t += dt;
        if (e->flash > 0) e->flash--;
        if (e->hit_t > 0) { e->hit_t += dt; if (e->hit_t > 0.35f) e->hit_t = 0; }
        if (e->dying) { e->death_t += dt; 
            if (--e->dying == 0) {   /* the wreck goes up */
                arc_v3 w = arc_v3_add(e->nav.pos, arc_v3_make(0, 0.3f, 0)); e->on = false;
                arc_fx_burst(&FX_FIRE, w, arc_v3_make(0, 1, 0), 12); arc_fx_burst(&FX_DEBRIS, w, arc_v3_make(0, 1, 0), 10); arc_fx_burst(&FX_SMOKE, w, arc_v3_make(0, 1, 0), 4);
                add_flash(w, 0xFF8030, 4, 7, 0, 14); play_at(s_blast, 0.35f, w);
            }
            continue;
        }
        if (e->age <= 30 || G.freeze || G.phase >= PHASE_DYING) continue;   /* popping in / frozen for tests / player down */
        arc_v3 c = enemy_centre(e);
        float dist = arc_v3_len(arc_v3_sub(arc_v3_make(G.pos.x, 0, G.pos.z), arc_v3_make(e->nav.pos.x, 0, e->nav.pos.z)));
        bool sees = dist < 30 && los(c, eye);
        if (e->kind == E_WALKER) tick_walker(e, i, dist, sees, dt); else tick_drone(e, dist, sees, dt);
        arc_nav_agent_update(&e->nav, NAV, dt);
        agents[n] = e->nav; map[n++] = i;
    }
    arc_nav_agents_separate(agents, n, NAV);
    for (int k = 0; k < n; k++) {   /* and out of the player's space */
        Enemy *e = &G.e[map[k]]; e->nav.pos = agents[k].pos;
        arc_v3 d = arc_v3_sub(e->nav.pos, G.pos); d.y = 0; float l = arc_v3_len(d), rr = e->nav.radius + RADIUS + 0.1f;
        if (l < rr && l > 1e-4f && !wall_at(G.pos.x + d.x * rr / l, G.pos.z + d.z * rr / l)) { e->nav.pos.x = G.pos.x + d.x * rr / l; e->nav.pos.z = G.pos.z + d.z * rr / l; }
    }
}

/* ---- what the shots hit ---- */
static void set_targets(void) {
    arc_shot_target t[1 + 2 * MAX_ENEMIES + MAX_BARRELS]; int n = 0;
    t[n++] = (arc_shot_target){ T_PLAYER, L_PLAYER, arc_v3_add(G.pos, arc_v3_make(0, 0.3f, 0)), arc_v3_add(G.pos, arc_v3_make(0, 1.5f, 0)), 0.35f };
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.e[i].on && !G.e[i].dying) {
        const Enemy *e = &G.e[i]; arc_v3 p = e->nav.pos;
        if (e->kind == E_WALKER) {
            t[n++] = (arc_shot_target){ T_BODY + i, L_ENEMY, arc_v3_add(p, arc_v3_make(0, 0.4f, 0)), arc_v3_add(p, arc_v3_make(0, 1.05f, 0)), 0.38f };   /* up to 1.43 */
            t[n++] = (arc_shot_target){ T_HEAD + i, L_ENEMY, arc_v3_add(p, arc_v3_make(0, 1.66f, 0)), arc_v3_add(p, arc_v3_make(0, 1.66f, 0)), 0.22f };
        } else t[n++] = (arc_shot_target){ T_BODY + i, L_ENEMY, enemy_centre(e), enemy_centre(e), 0.38f };
    }
    for (int i = 0; i < MAX_BARRELS; i++) if (G.b[i].on)
        t[n++] = (arc_shot_target){ T_BARREL + i, L_BARREL, arc_v3_add(G.b[i].p, arc_v3_make(0, 0.2f, 0)), arc_v3_add(G.b[i].p, arc_v3_make(0, 0.95f, 0)), 0.42f };
    arc_shots_targets(t, n);
}
static void tick_hits(void) {
    arc_shot_hit hits[ARC_SHOTS_HITS]; int nh = arc_shots_hits(hits, ARC_SHOTS_HITS);
    for (int k = 0; k < nh; k++) {
        const arc_shot_hit *h = &hits[k];
        if (h->user == U_BLAST) explode_shot(h->point);
        if (h->kind != ARC_HIT_TARGET) continue;
        bool mine = h->user == U_BLASTER || h->user == U_BLAST;
        if (mine) G.hits++;
        if (h->id == T_PLAYER && h->user == U_PLASMA) {
            int i = h->owner - T_BODY;
            hurt_player(12, i >= 0 && i < MAX_ENEMIES ? G.e[i].nav.pos : h->point);
        } else if (h->id >= T_BARREL) {
            light_barrel(h->id - T_BARREL, 1);
        } else if (mine) {
            bool head = h->id >= T_HEAD;
            int i = h->id - (head ? T_HEAD : T_BODY);
            if (i < 0 || i >= MAX_ENEMIES) continue;
            if (head) G.headshots++;
            G.hit_marker = 8;
            damage_enemy(i, (int)((float)shot_damage() * (head ? 2.5f : 1.0f)), head);
        }
    }
}

/* ---- barrels, pickups, waves ---- */
static void tick_world(void) {
    for (int i = 0; i < MAX_BARRELS; i++) if (G.b[i].on && G.b[i].fuse > 0 && --G.b[i].fuse == 0) explode_barrel(i);
    for (int i = 0; i < G.npickups; i++) {
        Pickup *p = &G.k[i];
        if (p->respawn > 0) { if (--p->respawn == 0) arc_fx_burst(&FX_PICK, arc_v3_add(p->p, arc_v3_make(0, 0.5f, 0)), arc_v3_make(0, 1, 0), 10); continue; }
        if (arc_v3_len(arc_v3_sub(arc_v3_make(p->p.x, 0, p->p.z), arc_v3_make(G.pos.x, 0, G.pos.z))) > 1.1f) continue;
        if (p->kind == PK_HEALTH && G.health >= 100) continue;
        if (p->kind == PK_AMMO && G.reserve >= MAX_RESERVE) continue;
        if (p->kind == PK_HEALTH) G.health = G.health + 40 > 100 ? 100 : G.health + 40;
        else G.reserve = G.reserve + 24 > MAX_RESERVE ? MAX_RESERVE : G.reserve + 24;
        p->respawn = 900;
        arc_fx_burst(&FX_PICK, arc_v3_add(p->p, arc_v3_make(0, 0.5f, 0)), arc_v3_make(0, 1, 0), 0);
        add_pop(arc_v3_add(p->p, arc_v3_make(0, 1.0f, 0)), p->kind == PK_HEALTH ? 0x60FF90 : 0xFFC040, 26, p->kind == PK_HEALTH ? "+40 HEALTH" : "+24 AMMO");
        add_flash(arc_v3_add(p->p, arc_v3_make(0, 0.8f, 0)), p->kind == PK_HEALTH ? 0x60FF90 : 0xFFC040, 3, 7, 4, 20); G.punch += 3;
        play_at(s_pickup, 0.6f, p->p);
    }
    if (G.phase == PHASE_PLAY) {
        if (G.to_spawn > 0 && --G.spawn_timer <= 0 && count_kind(-1) < 10) { spawn_one(); G.to_spawn--; G.spawn_timer = 45; }
        if (G.to_spawn == 0 && count_kind(-1) == 0) {
            G.phase = PHASE_BETWEEN; G.between = 180; G.banner = 0;
            G.power[PW_NIGHT] = 0; for (int i = 0; i < MAX_DROPS; i++) if (G.d[i].on && G.d[i].kind == PW_NIGHT) G.d[i].on = false;   /* the lights come back */
            if (G.wave_kills > 0) {   /* a supply drop out of the sky: magazine and damage in turn */
                int k = G.supply++ % 2 ? PW_DAMAGE : PW_MAG;
                if (k == PW_MAG && G.mag_up >= POWERS[PW_MAG].max) k = PW_DAMAGE;
                if (k == PW_DAMAGE && G.dmg_up >= POWERS[PW_DAMAGE].max) k = arc_rand_range(0, PW_NIGHT - 1);
                add_drop(k, arc_v3_make(MW * CELL / 2, 0, MH * CELL / 2 + 3), 14); G.wave_kills = 0;
            }
            G.reserve = G.reserve + 12 > MAX_RESERVE ? MAX_RESERVE : G.reserve + 12;
        }
    } else if (G.phase == PHASE_BETWEEN && --G.between <= 0) start_wave(G.wave + 1);
}

/* ---- the menu: ESC or START. The game stands still behind it, since tick() stops here ---- */
static void menu_open(int menu) {
    G.menu = menu; G.sure = 0; arc_play_bus(s_empty, ARC_BUS_SFX, 0.35f, 0);
    if (menu == MENU_NONE) { G.captured = arc_pad_in_use() < 0; G.hold_fire = true; }   /* (a pad needs no mouse) */
    else G.captured = false;
    arc_mouse_capture(G.captured);
}
static bool sure_button(int k, const char *label, const char *ask) {   /* asks once more: a run is lost with it */
    if (!arc_ui_button(G.sure == k ? ask : label)) return false;
    if (G.sure == k) return true;
    G.sure = k; return false;
}
static void tick_menu(void) {
    arc_ui_scale_auto(1280, 720, 0.75f, 4);
    if (font.id) arc_ui_set_font(font, 24.0f / (float)arc_font_size(font));
    arc_ui_theme t = arc_ui_get_theme(); t.panel = 0xD0141210; t.widget = 0xFF2E2822; t.hover = 0xFF4A3A28; t.active = 0xFFC06818; t.accent = 0xFFE08828; t.focus = 0xFFFFC040; t.text = 0xFFF4ECE0; t.spacing = 7; t.padding = 12; t.anim = 0.12f; arc_ui_set_theme(&t);
    bool back = arc_ui_back_pressed(), start = arc_pad_pressed(0, ARC_PAD_START);
    if (G.menu == MENU_PAUSE) {
        arc_ui_begin_anchored("", ARC_ANCHOR_CENTER, 0, 40, 340, 0);
        if (arc_ui_button("Resume") || back || start) menu_open(MENU_NONE);
        if (arc_ui_button("Options")) menu_open(MENU_OPTIONS);
        if (sure_button(1, "Restart", "Restart: lose this run?")) { keep_best(); reset(); menu_open(MENU_NONE); }
#ifndef __EMSCRIPTEN__
        if (sure_button(2, "Quit", "Quit: lose this run?")) { keep_best(); arc_quit(); }
#endif
        arc_ui_end();
    } else {
        Options o = options_now(); bool ch = false;
        arc_ui_begin_anchored("", ARC_ANCHOR_CENTER, 0, 40, 700, 0); arc_ui_columns(2);
        ch |= arc_ui_slider_int("Look speed", &o.sens, 20, 300);     ch |= arc_ui_slider_int("Effects volume", &o.effects, 0, 100);
        ch |= arc_ui_slider_int("Field of view", &o.fov, 60, 110);   ch |= arc_ui_slider_int("Music volume", &o.music, 0, 100);
        ch |= arc_ui_slider_int("Screen shake", &o.shake, 0, 100);   ch |= arc_ui_slider_int("Rumble", &o.rumble, 0, 100);
        ch |= arc_ui_toggle("Invert up and down", &o.invert);        ch |= arc_ui_toggle("Full screen", &o.fullscreen);
        ch |= arc_ui_toggle("Dusty air (off is faster)", &o.haze);
#ifdef __EMSCRIPTEN__
        arc_ui_label("");   /* (a browser sets the refresh) */
#else
        ch |= arc_ui_toggle("Vsync (no tearing)", &o.vsync);
#endif
        if (arc_ui_button("Defaults")) { bool full = o.fullscreen; o = OPTIONS_DEFAULT; o.fullscreen = full; ch = true; }
        if (arc_ui_button("Back") || back) menu_open(MENU_PAUSE);
        arc_ui_columns(1); arc_ui_end();
        if (start) menu_open(MENU_NONE);
        if (ch) { options_apply(&o); options_save(&o); }
    }
}

static void tick(void) {
    float dt = arc_dt(); arc_set_rumble(*RUMBLE);
    G.menu_t = arc_clampf(G.menu_t + (G.menu ? 0.12f : -0.2f), 0, 1);
    if (!G.menu && (arc_key_pressed(ARC_KEY_ESCAPE) || (G.phase != PHASE_OVER && arc_pad_pressed(0, ARC_PAD_START)))) {   /* (START begins again on the end screen) */
        menu_open(MENU_PAUSE); return; }
    if (G.menu) { tick_menu(); return; }
    G.shown_score += ((float)G.score - G.shown_score) * 0.2f; if (fabsf((float)G.score - G.shown_score) < 1) G.shown_score = (float)G.score;
    if (G.hurt_flash > 0) G.hurt_flash--;
    if (G.hit_marker > 0) G.hit_marker--;
    if (G.kill_marker > 0) G.kill_marker--;
    if (G.hurt_dir_t > 0) G.hurt_dir_t--;
    if (G.muzzle > 0) G.muzzle--;
    G.banner++;
    if (G.got_t > 0) G.got_t--;
    if (G.combo_t > 0 && --G.combo_t == 0) G.combo = 0;
    G.punch *= 0.86f; if (G.punch > 14) G.punch = 14;
    G.dark = arc_clampf(G.dark + (dark_wave(G.wave) && G.phase != PHASE_BETWEEN ? 1.0f : -1.0f) / 75.0f, 0, 1);
    G.goggles = arc_clampf(G.goggles + (G.power[PW_NIGHT] > 0 && G.phase < PHASE_DYING ? 1.0f : -1.0f) / 18.0f, 0, 1);
    G.hurt_fx *= 0.9f; G.hp_shown += ((float)G.health - G.hp_shown) * 0.08f;
    for (int i = 0; i < MAX_POPS; i++) if (G.pop[i].life && ++G.pop[i].t >= G.pop[i].life) G.pop[i].life = 0;
    for (int i = 0; i < MAX_FLASHES; i++) if (G.fl[i].life && ++G.fl[i].t >= G.fl[i].life) G.fl[i].life = 0;
    if (G.banner % 5 == 0) arc_fx_burst(&FX_DUST, arc_v3_add(G.pos, arc_v3_make(0, 1.6f, 0)), arc_v3_make(1, 0.1f, 0), 0);
    if (G.health > 0 && G.health <= 25 && G.phase < PHASE_DYING && G.banner % 50 == 0) { arc_play(s_beat, 0.8f, 0); rumble(0.3f, 0, 0.14f); }
    if (G.phase == PHASE_OVER) {
        if (arc_key_pressed(ARC_KEY_R) || arc_key_pressed(ARC_KEY_ENTER) || arc_pad_pressed(0, ARC_PAD_START)) reset();
    } else if (G.phase == PHASE_DYING) {
        if (--G.dying <= 0) G.phase = PHASE_OVER;
    } else tick_player(dt);
    set_targets();
    if (G.hit_stop > 0) G.hit_stop--; else tick_enemies(dt);   /* a held breath after a big hit */
    set_targets();   /* where they are now, for this tick's projectiles */
    arc_shots_update(dt);
    tick_hits();
    tick_world();
    tick_drops(dt);
    rig.target = eye_pos(); rig.yaw = G.yaw; rig.pitch = G.pitch + G.kick;
    rig.fov_y = (*FOV + G.punch) * 0.0174533f;
    rig.look_pending = G.captured ? 0.0028f * *SENS : 0; rig.look_invert = opt_invert;   /* 0.10.27: the view turns every frame on fast screens */
    arc_cam_rig_update(&rig, dt);
}

/* ---- drawing ---- */
static int newest_power(void) { int b = -1; for (int i = 0; i < PW_NIGHT; i++) if (G.power[i] > 0 && (b < 0 || G.power[i] > G.power[b])) b = i; return b; }
static void draw_drops(void) {
    for (int i = 0; i < MAX_DROPS; i++) if (G.d[i].on) {
        const Drop *d = &G.d[i]; uint32_t rgb = POWERS[d->kind].rgb; float t = (float)d->life;
        if (d->life < 180 && (d->life / 8) % 2) continue;   /* blinks before it goes */
        arc_v3 c = arc_v3_add(d->p, arc_v3_make(0, 0.85f + d->y + 0.08f * arc_sinf(t * 0.08f), 0));
        arc_draw_mesh_styled(m_ball, arc_m4_trs_y(c, 0, arc_v3_make(0.3f, 0.3f, 0.3f)), &(arc_mesh_style){ .tint = rgb, .emissive = 3 });
        for (int k = 0; k < 2; k++) {   /* a cage of two cubes turning against each other */
            arc_m4 m = arc_m4_mul(arc_m4_translate(c), arc_m4_mul(arc_m4_rotate_y(t * (k ? -0.05f : 0.035f)), arc_m4_mul(arc_m4_rotate_x(0.785f), arc_m4_rotate_z(0.615f + t * 0.01f))));
            arc_draw_mesh_styled(m_cage, arc_m4_mul(m, arc_m4_scale(arc_v3_make(0.5f - 0.1f * (float)k, 0.5f - 0.1f * (float)k, 0.5f - 0.1f * (float)k))), &(arc_mesh_style){ .tint = rgb, .hologram = 0.7f });
        }
        arc_draw_mesh_styled(m_ball, arc_m4_trs_y(arc_v3_add(d->p, arc_v3_make(0, 5, 0)), 0, arc_v3_make(0.16f, 10, 0.16f)), &(arc_mesh_style){ .tint = rgb, .emissive = 1, .transparency = 0.82f, .additive = true });   /* a beam to find it by */
        arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = d->p.x, .z = d->p.z, .size = 1.6f, .fill_rgb = rgb, .fill_alpha = 0.7f, .pulse = 2, .pulse_amount = 0.5f });
        arc_light_point(c, rgb, 2.2f, 6);
    }
}
static void draw_flashes(void) {
    for (int i = 0; i < MAX_FLASHES; i++) if (G.fl[i].life) {
        const Flash *f = &G.fl[i]; float t = (float)f->t / (float)f->life, k = 1 - t;
        arc_light_point(f->p, f->rgb, f->light * k * k, f->range);
        if (f->ring > 0) arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = f->p.x, .z = f->p.z, .size = 0.4f + f->ring * arc_ease_out_cubic(t), .inner = 0.75f + 0.2f * t, .fill_rgb = f->rgb, .fill_alpha = 0.55f * k });
    }
}
static void draw_gun(void) {
    if (G.phase >= PHASE_DYING) return;
    arc_v2 mp = arc_mouse_pending();   /* follow the camera's per-frame turn (rig.look_pending), not just the tick's */
    float vyaw = G.yaw - mp.x * rig.look_pending, vpitch = arc_clampf(G.pitch + G.kick - mp.y * rig.look_pending * (opt_invert ? -1.0f : 1.0f), -1.55f, 1.55f);
    float bob = G.bob_w;
    float rel = G.reload > 0 ? arc_sinf(3.14159f * (1.0f - (float)G.reload / 80.0f)) : 0;   /* dips down and turns while reloading */
    arc_v3 local = arc_v3_make(-0.2f + G.sway_x + arc_sinf(G.bob_t) * 0.012f * bob,
                               -0.13f + G.sway_y - fabsf(arc_cosf(G.bob_t)) * 0.012f * bob - rel * 0.12f,
                               0.36f - G.kick_rot * 0.05f - G.retract);
    arc_m4 m = arc_m4_translate(eye_pos());
    m = arc_m4_mul(m, arc_m4_rotate_y(vyaw));
    m = arc_m4_mul(m, arc_m4_rotate_x(-vpitch));
    m = arc_m4_mul(m, arc_m4_translate(local));
    m = arc_m4_mul(m, arc_m4_rotate_x(-G.kick_rot * 0.12f - rel * 0.6f));
    m = arc_m4_mul(m, arc_m4_rotate_z(rel * 0.5f));
    int pw = newest_power();   /* it takes on the colour of the newest power-up, and blinks as that runs out */
    float glow = pw >= 0 && (G.power[pw] > 120 || (G.power[pw] / 10) % 2) ? 0.10f + 0.04f * arc_sinf((float)G.banner * 0.15f) : 0;
    arc_draw_mesh_styled(m_gun, m, &(arc_mesh_style){ .emissive = G.muzzle > 0 ? 0.4f : glow, .tint = glow > 0 ? mix_rgb(0xFFFFFF, POWERS[pw].rgb, 0.6f) : 0xFFFFFF });
    if (G.muzzle > 0) {   /* the flash itself: a hot ball, a different size each shot */
        float z = 0.05f + 0.025f * (float)((G.shots * 7 + G.muzzle) % 3);
        arc_draw_mesh_styled(m_ball, arc_m4_trs_y(muzzle_pos(), 0, arc_v3_make(z, z, z)), &(arc_mesh_style){ .tint = pw >= 0 ? POWERS[pw].rgb : 0xFFC060, .emissive = 8 });
    }
    if (glow > 0) arc_light_point(muzzle_pos(), POWERS[pw].rgb, 0.5f, 3);
    if (G.muzzle > 0) arc_light_point(muzzle_pos(), 0xFFB050, 6.0f, 9);
}
static void draw_eyes(arc_v3 head, float yaw, float apart, float size) {   /* what gives them away when the lights are out */
    if (G.dark < 0.3f) return;
    arc_v3 f = fwd_flat(yaw), r = right_of(yaw);
    for (int k = apart > 0 ? -1 : 1; k < 2; k += 2)
        arc_draw_mesh_styled(m_ball, arc_m4_trs_y(arc_v3_add(head, arc_v3_add(arc_v3_scale(f, 0.2f), arc_v3_scale(r, apart * (float)k))), 0, arc_v3_make(size, size, size)), &(arc_mesh_style){ .tint = 0xFF2818, .emissive = 5 * G.dark });
    arc_light_point(arc_v3_add(head, arc_v3_scale(f, 0.5f)), 0xFF3020, 0.5f * G.dark, 3);
}
static float heat(void) { return 0.6f * G.dark * G.goggles; }   /* robots run warm: the goggles pick them out */
static void draw_walker(const Enemy *e) {
    arc_anim_layer L[3]; int n = 0;
    float speed = sqrtf(e->nav.vel.x * e->nav.vel.x + e->nav.vel.z * e->nav.vel.z);
    if (e->dying) L[n++] = (arc_anim_layer){ clip_death, e->death_t, 1, false };
    else if (e->windup > 0) L[n++] = (arc_anim_layer){ e->melee ? clip_punch : clip_shoot, e->attack_t * (e->melee ? 1.6f : 1.0f), 1, false };
    else {
        float w = arc_clampf(speed / 1.5f, 0, 1);
        L[n++] = (arc_anim_layer){ clip_idle, e->anim_t, 1.0f - w + 0.001f, true };
        L[n++] = (arc_anim_layer){ clip_walk, e->anim_t * 1.2f, w, true };
    }
    if (e->hit_t > 0 && !e->dying) L[n++] = (arc_anim_layer){ clip_hit, e->hit_t, 1.5f, false };
    float pop = e->age < 20 ? arc_ease_out_back((float)e->age / 20.0f) : 1.0f;
    static arc_pose pose; arc_anim_pose(a_walker, L, n, &pose);
    arc_draw_mesh_posed_styled(m_walker, arc_m4_trs_y(e->nav.pos, e->yaw, arc_v3_make(pop, pop, pop)), a_walker, &pose,
                               &(arc_mesh_style){ .whiten = e->flash > 0 ? 0.8f : 0,
                                                  .emissive = e->windup > 0 && !e->melee ? 0.4f * (1.0f - (float)e->windup / 32.0f) : heat(),
                                                  .charred = e->dying ? arc_clampf(e->death_t, 0, 0.8f) : 0 });
    if (e->windup > 0 && !e->melee)   /* the arm cannon charging: fair warning */
        arc_light_point(arc_v3_add(arc_v3_add(e->nav.pos, arc_v3_make(0, 1.2f, 0)), arc_v3_scale(fwd_flat(e->yaw), 0.5f)), 0xFF40FF,
                        3.0f * (1.0f - (float)e->windup / 32.0f), 5);
}
static bool flicker(int k) { return (float)((uint32_t)(G.banner / 3 * 7919 + k * 104729) % 17) / 17.0f >= G.dark; }   /* a lamp failing: on ever more rarely */
static void add_lamps(void) {   /* a hood on the wall with a warm light that shines down and out, so none of it goes through the wall */
    static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) if (MAP[z][x] == 'L')
        for (int k = 0; k < 4; k++) if (!solid(cell_at(x + DX[k], z + DZ[k]))) {
            arc_v3 out = arc_v3_make((float)DX[k], 0, (float)DZ[k]), p = arc_v3_add(cell_centre(x, z), arc_v3_scale(out, CELL / 2)); p.y = 2.5f;
            float yaw = arc_atan2f(out.x, out.z); bool on = !light_baked || flicker(x * 3 + z);   /* (all lit for the light grid's bake) */
            arc_draw_mesh(m_hood, arc_m4_trs_y(arc_v3_add(p, arc_v3_scale(out, 0.16f)), yaw, arc_v3_make(0.42f, 0.08f, 0.34f)), 0x302C28);
            p = arc_v3_add(p, arc_v3_scale(out, 0.2f)); p.y -= 0.08f;
            arc_draw_mesh_styled(m_ball, arc_m4_trs_y(p, 0, arc_v3_make(0.16f, 0.12f, 0.16f)), &(arc_mesh_style){ .tint = on ? 0xFFC070 : 0x302820, .emissive = on ? 6.0f : 0 });
            if (on) arc_light_spot(p, arc_v3_make(out.x * 0.5f, -1, out.z * 0.5f), 0xFFA850, 11.0f, 12, 0.6f, 1.15f);
        }
}
static void draw_level(void *user) {   /* what stays put: drawn each frame, and once for the light grid's bake */
    (void)user;
    float W = (float)MW * CELL, H = (float)MH * CELL;
    if (relief_now != *RELIEF) set_relief();   /* 0.10.71 `set relief ...` */
    arc_draw_mesh_styled(m_floor, arc_m4_trs_y(arc_v3_make(W / 2, 0, H / 2), 0, arc_v3_make(W, 1, H)), &(arc_mesh_style){ .uv_scale = 10 });
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) {
        char c = MAP[z][x]; arc_v3 p = cell_centre(x, z);
        if (is_wall(c)) arc_draw_mesh_styled(m_wall, arc_m4_trs_y(arc_v3_add(p, arc_v3_make(0, 1.5f, 0)), 0, arc_v3_make(CELL, 3, CELL)),
                                          &(arc_mesh_style){ .uv_mirror = (x + z) % 2 == 1, .tint = (x * 7 + z * 3) % 3 == 0 ? 0xE8D8C8 : 0xFFFFFF });
        else if (c == 'C') {   /* two crates stacked, a little turned: full cover */
            arc_draw_mesh(m_crate, arc_m4_trs_y(p, (float)((x + z) % 3) * 0.2f, arc_v3_make(1, 1, 1)), 0xFFFFFF);
            arc_draw_mesh(m_crate, arc_m4_trs_y(arc_v3_add(p, arc_v3_make(0, 1.3f, 0)), (float)((x * 3 + z) % 5) * 0.15f - 0.3f, arc_v3_make(0.95f, 0.95f, 0.95f)), 0xFFFFFF);
        }
    }
}
/* ---- HUD: sizes are for a 720-line window and grow with it ---- */
static float U = 1;
static float hud(float x, float y, float px, uint32_t rgb, int flags, const char *t) {   /* px = the line height at 720 lines */
    px *= U;
    if (font.id) return arc_font_draw_aligned(font, x, y, px / (float)arc_font_size(font), rgb, flags, t);
    arc_draw_text_ex(x, y, arc_maxf(1, floorf(px / 12)), rgb, flags, t); return 0;   /* no font file: ARC's own */
}
static void bar(float x, float y, float w, float h, float k, uint32_t rgb) {
    arc_draw_rect(x, y, w, h, arc_rgba(0x000000, 0.45f)); arc_draw_rect(x, y, w * arc_clampf(k, 0, 1), h, rgb);
}
static void draw_hud(void) {
    enum { C = ARC_TEXT_CENTER | ARC_TEXT_SHADOW, R = ARC_TEXT_RIGHT | ARC_TEXT_SHADOW, L = ARC_TEXT_SHADOW };
    float SW = (float)arc_width(), SH = (float)arc_height(), cx = SW / 2, cy = SH / 2; U = SH / 720.0f;
    const float M = 24 * U;
    /* floating numbers: pop up, drift, fade */
    for (int i = 0; i < MAX_POPS; i++) if (G.pop[i].life) {
        const Pop *p = &G.pop[i]; float t = (float)p->t / (float)p->life; arc_v2 q;
        if (!arc_world_to_screen(arc_v3_add(p->p, arc_v3_make(0, 0.7f * arc_ease_out_cubic(t), 0)), &q)) continue;
        float pop = p->t < 8 ? 0.6f + 0.7f * (float)p->t / 8.0f : arc_maxf(1.0f, 1.3f - 0.05f * (float)(p->t - 8));
        hud(q.x, q.y, p->px * pop, arc_rgba(p->rgb, t > 0.6f ? (1 - t) / 0.4f : 1), C, p->text);
    }
    if (G.phase < PHASE_DYING) {   /* the crosshair opens as the gun kicks (and shows three marks for a triple shot); ticks on a hit, red on a kill */
        float gap = (6 + G.kick * 300) * U, l = 8 * U, w = arc_maxf(2, 2 * U); int pw = newest_power(); uint32_t col = pw >= 0 ? POWERS[pw].rgb : 0xFFFFFF;
        arc_draw_line2d(cx - gap - l, cy, cx - gap, cy, w, col); arc_draw_line2d(cx + gap, cy, cx + gap + l, cy, w, col);
        arc_draw_line2d(cx, cy - gap - l, cx, cy - gap, w, col); arc_draw_line2d(cx, cy + gap, cx, cy + gap + l, w, col);
        if (G.power[PW_TRIPLE] > 0) for (int k = -1; k <= 1; k += 2) { float x = cx + (float)k * 0.07f * SH / (2 * tanf(rig.fov_y / 2)); arc_draw_line2d(x, cy - l / 2, x, cy + l / 2, w, col); }
        if (G.hit_marker > 0 || G.kill_marker > 0) {
            uint32_t hc = G.kill_marker > 0 ? 0xFF3030 : 0xFFFFFF; float a = (G.kill_marker > 0 ? 7.0f + (float)G.kill_marker * 0.5f : 7.0f) * U, b = a + 8 * U, hw = 2.5f * U;
            arc_draw_line2d(cx - b, cy - b, cx - a, cy - a, hw, hc); arc_draw_line2d(cx + a, cy - a, cx + b, cy - b, hw, hc);
            arc_draw_line2d(cx - b, cy + b, cx - a, cy + a, hw, hc); arc_draw_line2d(cx + a, cy + a, cx + b, cy + b, hw, hc);
        }
    }
    /* top left: score */
    hud(M, 14 * U, 40, 0xFFFFFF, L, arc_fmt("SCORE %d", (int)(G.shown_score + 0.5f)));
    hud(M, 54 * U, 20, 0xB8C4D0, L, arc_fmt("BEST %d    KILLS %d", G.best, G.kills));
    /* top middle: the wave, and how much of it is left */
    if (G.phase <= PHASE_BETWEEN) {
        int left = count_kind(-1) + G.to_spawn, all = arc_mini(3 + 2 * G.wave, 24);
        hud(cx, 12 * U, 24, 0xFFC040, C, arc_fmt("WAVE %d", G.wave));
        bar(cx - 90 * U, 42 * U, 180 * U, 5 * U, 1 - (float)left / (float)all, 0xFFC040);
        if (left > 0) hud(cx, 50 * U, 18, 0xB8C4D0, C, arc_fmt("%d LEFT", left));
    }
    if (G.combo > 1) {   /* right of the crosshair: the combo and the time it has left */
        float k = (float)G.combo_t / (float)COMBO_TICKS, px = 38 + 12 * arc_clampf((float)(G.combo_t - COMBO_TICKS + 12) / 12.0f, 0, 1);
        uint32_t col = mix_rgb(0xFFE060, 0xFF4060, arc_clampf((float)(G.combo - 2) / 4.0f, 0, 1));
        hud(cx + 150 * U, cy - 30 * U, px, col, L, arc_fmt("x%d", G.combo < 5 ? G.combo : 5));
        hud(cx + 200 * U, cy - 14 * U, 18, 0xFFFFFF, L, arc_fmt("%d KILLS", G.combo));
        bar(cx + 150 * U, cy + 16 * U, 110 * U, 4 * U, k, col);
    }
    {   /* bottom left: health, in ten blocks; what was just lost stays white for a moment */
        float x = M, y = SH - 44 * U, w = 25 * U, h = 18 * U; uint32_t col = G.health > 50 ? 0x60E080 : G.health > 25 ? 0xFFC040 : 0xFF4040;
        for (int i = 0; i < 10; i++) {
            float lo = (float)i * 10, xx = x + (float)i * (w + 3 * U);
            arc_draw_rect(xx, y, w, h, arc_rgba(0x000000, 0.45f));
            arc_draw_rect(xx, y, w * arc_clampf((G.hp_shown - lo) / 10, 0, 1), h, 0xFFFFFF);
            arc_draw_rect(xx, y, w * arc_clampf(((float)G.health - lo) / 10, 0, 1), h, col);
        }
        hud(x, y - 40 * U, 34, col, L, arc_fmt("%d", G.health));
        hud(x + 66 * U, y - 28 * U, 18, 0xB8C4D0, L, "HEALTH");
        float ux = x + 160 * U;
        if (G.dmg_up) ux += hud(ux, y - 28 * U, 18, POWERS[PW_DAMAGE].rgb, L, arc_fmt("DAMAGE +%d%%", 25 * G.dmg_up)) + 14 * U;
        if (G.mag_up) hud(ux, y - 28 * U, 18, POWERS[PW_MAG].rgb, L, arc_fmt("MAGAZINE %d", mag_size()));
    }
    {   /* bottom right: ammo, a pip a shot; the running power-ups stand on top */
        int cap = mag_size(); float pw = arc_minf(12 * U, 260 * U / (float)cap), x1 = SW - M;
        for (int i = 0; i < cap; i++) arc_draw_rect(x1 - (float)(cap - i) * pw, SH - 44 * U, pw - 3 * U, 18 * U, i < G.mag ? (G.mag <= cap / 4 ? 0xFF6040 : 0xFFE0A0) : arc_rgba(0x000000, 0.45f));
        hud(x1, SH - 88 * U, 42, G.mag == 0 ? 0xFF5050 : 0xFFFFFF, R, arc_fmt("%d / %d", G.mag, G.reserve));
        float y = SH - 126 * U;
        for (int i = 0; i < PW_TIMED; i++) if (G.power[i] > 0) {
            if (G.power[i] > 120 || (G.power[i] / 10) % 2) hud(x1, y, 24, POWERS[i].rgb, R, POWERS[i].title);
            bar(x1 - 150 * U, y + 27 * U, 150 * U, 4 * U, (float)G.power[i] / (float)POWERS[i].ticks, POWERS[i].rgb);
            y -= 40 * U;
        }
    }
    if (G.reload > 0) {
        bar(cx - 60 * U, cy + 44 * U, 120 * U, 5 * U, 1.0f - (float)G.reload / 80.0f, 0xFFC040);
        hud(cx, cy + 52 * U, 20, 0xFFC040, C, "RELOADING");
    } else if (G.mag == 0 && G.phase < PHASE_DYING)
        hud(cx, cy + 44 * U, 22, 0xFF5050, C, G.reserve > 0 ? "R TO RELOAD" : "NO AMMO");
    if (G.hurt_dir_t > 0) {   /* a red arrow toward whoever hit you */
        float rel = arc_wrap_angle(G.hurt_dir - G.yaw), a = (float)G.hurt_dir_t / 60.0f;
        float sx = -arc_sinf(rel), sy = -arc_cosf(rel), d = 90 * U, e = 14 * U;   /* screen: right is -rel */
        arc_v2 tip = arc_v2_make(cx + sx * (d + 22 * U), cy + sy * (d + 22 * U)), l = arc_v2_make(cx + sx * d - sy * e, cy + sy * d + sx * e), rr = arc_v2_make(cx + sx * d + sy * e, cy + sy * d - sx * e);
        uint32_t col = arc_rgba(0xFF3030, a);
        arc_draw_line2d(l.x, l.y, tip.x, tip.y, 4 * U, col); arc_draw_line2d(rr.x, rr.y, tip.x, tip.y, 4 * U, col);
    }
    if (G.hurt_flash > 0 && !sh_hurt.id) arc_draw_rect(0, 0, SW, SH, arc_rgba(0xFF2020, 0.3f * (float)G.hurt_flash / 20.0f));   /* (else hurt.arcshader shows it) */
    if (G.got_t > 0 && G.phase < PHASE_DYING) {   /* the power-up you just took */
        float t = 1 - (float)G.got_t / 110.0f, sc = t < 0.12f ? arc_ease_out_back(t / 0.12f) : 1, a = t > 0.75f ? (1 - t) * 4 : 1; uint32_t rgb = POWERS[G.got].rgb;
        float w = 330 * U * sc, y = SH * 0.76f;
        arc_draw_rect(cx - w / 2, y, w, 44 * U, arc_rgba(0x000000, 0.45f * a));
        arc_draw_rect(cx - w / 2, y, w, 3 * U, arc_rgba(rgb, a)); arc_draw_rect(cx - w / 2, y + 41 * U, w, 3 * U, arc_rgba(rgb, a));
        if (sc > 0.2f) hud(cx, y + 5 * U, 34 * sc, arc_rgba(rgb, a), C, POWERS[G.got].title);
    }
    if (G.phase == PHASE_BETWEEN || (G.phase == PHASE_PLAY && G.banner < 90)) {
        float t = arc_clampf((float)G.banner / 20.0f, 0, 1), sc = arc_ease_out_back(t);
        const char *msg = G.phase == PHASE_BETWEEN ? arc_fmt("WAVE %d CLEAR", G.wave) : arc_fmt("WAVE %d", G.wave);
        if (sc > 0.1f) hud(cx, SH * 0.2f, 76 * sc, 0xFFC040, C, msg);
        if (t >= 1) hud(cx, SH * 0.2f + 80 * U, 24, 0xFFFFFF, C, G.phase == PHASE_BETWEEN ? (count_drops() ? "SUPPLY DROP IN THE YARD" : dark_wave(G.wave + 1) ? "THE POWER IS FAILING" : "GET READY") : dark_wave(G.wave) ? "LIGHTS OUT - GET THE GOGGLES" : "SCRAP THEM ALL");
    }
    if (!G.captured && G.phase < PHASE_DYING && !arc_headless() && !arc_touch_pad_shown()) hud(cx, SH * 0.72f, 26, 0xFFFFFF, C, "CLICK TO PLAY  -  ESC FOR THE MENU");
    if (G.phase == PHASE_OVER) {
        arc_draw_rect(0, 0, SW, SH, arc_rgba(0x000000, 0.55f));
        hud(cx, SH * 0.26f, 92, 0xFF6060, C, "SCRAPPED");
        hud(cx, SH * 0.26f + 100 * U, 48, 0xFFFFFF, C, G.score >= G.best && G.score > 0 ? arc_fmt("NEW BEST %d", G.score) : arc_fmt("SCORE %d   BEST %d", G.score, G.best));
        hud(cx, SH * 0.26f + 160 * U, 26, 0xC0C8D0, C,
            arc_fmt("WAVE %d    KILLS %d    HEADSHOTS %d    BEST COMBO %d    ACCURACY %d%%", G.wave, G.kills, G.headshots, G.best_combo, G.shots ? arc_mini(100, G.hits * 100 / G.shots) : 0));
        hud(cx, SH * 0.26f + 220 * U, 30, 0xFFC040, C, arc_touch_pad_shown() ? "TAP MENU TO RESTART" : "R TO RESTART");
    }
}

static void draw(float alpha) {
    (void)alpha;
    arc_camera cam = arc_cam_rig_camera(&rig);
    { arc_v3 rt = right_of(G.yaw); cam.up = arc_v3_add(cam.up, arc_v3_scale(rt, G.roll)); }
    arc_set_camera(&cam);
    {   /* the lens: colour fringes when it hurts, a closing dark edge when you are nearly done */
        float low = G.health <= 25 && G.phase < PHASE_DYING ? 0.5f + 0.5f * arc_cosf((float)(G.banner % 50) * 0.12566f) : 0;
        /* full-screen shaders (0.10.58), there only while they do something: the goggles, the hurt look over them, the menu's blur over all */
        float hit = (float)G.hurt_flash / 20.0f, on = G.goggles; int left = G.power[PW_NIGHT], n = 0; arc_shader look[3] = { { 0 }, { 0 }, { 0 } };
        if (left > 0 && left < 120 && (left / 7) % 3 == 0) on *= 0.55f;   /* the battery going */
        if (on > 0) { arc_shader_set(sh_night, "on", on); look[n++] = sh_night; }
        if (hit > 0 || low > 0) { arc_shader_set(sh_hurt, "hit", hit); arc_shader_set(sh_hurt, "low", low > 0 ? 0.4f + 0.6f * low : 0); look[n++] = sh_hurt; }
        if (G.menu_t > 0) { arc_shader_set(sh_pause, "on", G.menu_t * G.menu_t * (3 - 2 * G.menu_t)); look[n++] = sh_pause; }   /* out of focus behind the menu */
        float bright = 1.9f * (1 + 15.0f * on * G.dark * (G.muzzle > 0 ? 0.03f : 1));   /* the goggles' tube: far brighter in the dark, less so for a shot's flash */
        arc_set_post(&(arc_post){ .shaders = { look[0], look[1], look[2] }, .bloom = 0.4f, .bloom_threshold = 1.6f, .tonemap = true, .exposure = bright, .vignette = 0.25f + 0.3f * low, .contrast = 0.05f, .taa = *TAA > 0, .fxaa = *TAA <= 0,
                                  .aberration = arc_clampf(G.hurt_fx * 0.8f + 0.15f * low, 0, 1), .ssao = 0.9f, .ssao_radius = 0.5f, .ssao_ambient = true });
    }
    float dk = light_baked ? G.dark * G.dark * (3 - 2 * G.dark) : 0;   /* lights out; the light grid is baked with everything lit, whichever wave it is */
    arc_set_sky_ex(mix_rgb(0x2C4884, 0x04060C, dk), mix_rgb(0xD08848, 0x0A0E18, dk), mix_rgb(0x302820, 0x040404, dk));
    arc_set_fog(mix_rgb(0xC08858, 0x070A12, dk), 22, 70);
    arc_set_light(arc_v3_make(-0.75f, 0.62f, 0.45f), mix_rgb(0xFFC890, 0x18202E, dk), mix_rgb(0x586078, 0x0C1016, dk));   /* a low evening sun, or next to nothing */
    arc_set_shadows(arc_v3_make(G.pos.x, 0, G.pos.z), 22, 2048);
    /* the air: dust that the low sun and the lamps shine through (0.10.54), thickest near the ground */
    arc_haze air = { .density = 0.028f * *HAZE, .rgb = 0xFFE0C0, .height = 0.3f, .falloff = 1.1f, .sun = 0.75f, .lamps = 1.3f, .ambient = 0.2f, .forward = 0.35f, .distance = 30, .steps = 16 };
    arc_set_haze(*HAZE > 0 ? &air : NULL);
    add_lamps();
    if (!light_baked) { arc_light_grid_bake(light_grid, draw_level, NULL); light_baked = true; }   /* once: from MAP, with the sun, sky and lamps */
    if (arc_light_grid_ready(light_grid)) arc_set_light_grid(light_grid, 1 - 0.97f * dk);
    draw_level(NULL);
    for (int i = 0; i < G.nspawns; i++) {
        arc_v3 p = G.spawns[i];
        arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = p.x, .z = p.z, .size = 1.8f, .inner = 0.8f, .fill_rgb = 0xFF7020, .fill_alpha = 0.35f, .pulse = 1, .pulse_amount = 0.3f });
    }
    for (int i = 0; i < MAX_BARRELS; i++) if (G.b[i].on) {
        const Barrel *b = &G.b[i];
        float jitter = b->fuse > 0 ? 0.04f * arc_sinf((float)b->fuse * 2.5f) : 0;   /* shudders before it goes */
        arc_draw_mesh_styled(m_barrel, arc_m4_trs_y(arc_v3_add(b->p, arc_v3_make(jitter, 0, 0)), (float)i * 0.7f, arc_v3_make(1, 1, 1)),
                             &(arc_mesh_style){ .emissive = b->fuse > 0 ? 0.8f : 0 });
    }
    for (int i = 0; i < G.npickups; i++) if (G.k[i].respawn == 0) {
        const Pickup *p = &G.k[i]; float t = (float)G.banner;
        uint32_t rgb = p->kind == PK_HEALTH ? 0x60FF90 : 0xFFB040;
        arc_draw_mesh(m_pickup[p->kind], arc_m4_trs_y(arc_v3_add(p->p, arc_v3_make(0, 0.35f + 0.08f * arc_sinf(t * 0.07f), 0)), t * 0.03f, arc_v3_make(1, 1, 1)), 0xFFFFFF);
        arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = p->p.x, .z = p->p.z, .size = 1.2f, .fill_rgb = rgb, .fill_alpha = 0.6f, .pulse = 2, .pulse_amount = 0.5f });
        arc_light_point(arc_v3_add(p->p, arc_v3_make(0, 0.8f, 0)), rgb, 0.9f, 4);
    }
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.e[i].on) {
        const Enemy *e = &G.e[i];
        if (e->age < 30) arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = e->nav.pos.x, .z = e->nav.pos.z, .size = 2.6f * (1.0f - (float)e->age / 40.0f), .fill_rgb = 0xFF7020, .fill_alpha = 0.7f });
        if (e->kind == E_WALKER) { draw_walker(e); if (!e->dying && e->age > 10) draw_eyes(arc_v3_add(e->nav.pos, arc_v3_make(0, 1.68f, 0)), e->yaw, 0.055f, 0.05f); }
        else {
            float pop = 0.8f * (e->age < 20 ? arc_ease_out_back((float)e->age / 20.0f) : 1.0f), tilt = arc_clampf(e->nav.vel.x * 0.05f, -0.3f, 0.3f);
            arc_m4 m = arc_m4_mul(arc_m4_trs_y(enemy_centre(e), e->yaw, arc_v3_make(pop, pop, pop)), arc_m4_rotate_z(tilt));
            arc_draw_mesh_styled(m_drone, m, &(arc_mesh_style){ .whiten = e->flash > 0 ? 0.8f : 0, .emissive = e->cool > 40 ? 0.5f : heat() });
            arc_light_point(enemy_centre(e), 0xFF3020, 0.9f, 4);
            draw_eyes(enemy_centre(e), e->yaw, 0, 0.12f);
        }
    }
    draw_drops(); draw_flashes();
    arc_draw_decals();
    arc_shots_draw();
    arc_draw_particles();
    draw_gun();
    if (!G.menu) { draw_hud(); return; }
    U = (float)arc_height() / 720.0f;
    hud((float)arc_width() / 2, 62 * U, 70, 0xFFC040, ARC_TEXT_CENTER | ARC_TEXT_SHADOW, G.menu == MENU_PAUSE ? "PAUSED" : "OPTIONS");
    if (G.menu == MENU_PAUSE) hud((float)arc_width() / 2, 142 * U, 24, 0xFFFFFF, ARC_TEXT_CENTER | ARC_TEXT_SHADOW, arc_fmt("WAVE %d    SCORE %d    BEST %d", G.wave, G.score, G.best));
}

static void dump(arc_json *j) {
    static const char *ph[] = { "play", "between", "dying", "over" };
    static const char *mn[] = { "none", "pause", "options" };
    arc_json_str_k(j, "menu", mn[G.menu]); Options o = options_now(); arc_json_obj_k(j, "options"); arc_json_int_k(j, "sens", o.sens); arc_json_int_k(j, "fov", o.fov); arc_json_int_k(j, "shake", o.shake);
    arc_json_int_k(j, "rumble", o.rumble); arc_json_int_k(j, "effects", o.effects); arc_json_int_k(j, "music", o.music); arc_json_bool_k(j, "invert", o.invert); arc_json_bool_k(j, "haze", o.haze); arc_json_end(j);
    arc_json_str_k(j, "phase", ph[G.phase]); arc_json_int_k(j, "wave", G.wave); arc_json_int_k(j, "score", G.score);
    arc_json_int_k(j, "best", G.best); arc_json_int_k(j, "kills", G.kills); arc_json_int_k(j, "headshots", G.headshots);
    arc_json_int_k(j, "health", G.health); arc_json_int_k(j, "mag", G.mag); arc_json_int_k(j, "reserve", G.reserve);
    arc_json_bool_k(j, "reloading", G.reload > 0); arc_json_num_k(j, "dark", G.dark); arc_json_num_k(j, "goggles", G.goggles);
    arc_json_int_k(j, "mag_size", mag_size()); arc_json_int_k(j, "shot_damage", shot_damage()); arc_json_int_k(j, "combo", G.combo); arc_json_int_k(j, "best_combo", G.best_combo);
    arc_json_obj_k(j, "power"); for (int i = 0; i < PW_TIMED; i++) arc_json_int_k(j, POWERS[i].name, G.power[i]); arc_json_end(j);   /* ticks left */
    arc_json_arr_k(j, "drops"); for (int i = 0; i < MAX_DROPS; i++) if (G.d[i].on) { arc_json_obj(j); arc_json_str_k(j, "kind", POWERS[G.d[i].kind].name); arc_json_num_k(j, "x", G.d[i].p.x); arc_json_num_k(j, "y", G.d[i].y); arc_json_num_k(j, "z", G.d[i].p.z); arc_json_end(j); } arc_json_end(j);
    arc_json_num_k(j, "x", G.pos.x); arc_json_num_k(j, "y", G.pos.y); arc_json_num_k(j, "z", G.pos.z);
    arc_json_num_k(j, "yaw_deg", G.yaw * 57.29578f); arc_json_num_k(j, "pitch_deg", G.pitch * 57.29578f);
    arc_json_int_k(j, "shots", G.shots); arc_json_int_k(j, "hits", G.hits);
    arc_json_int_k(j, "enemies", count_kind(-1)); arc_json_int_k(j, "walkers", count_kind(E_WALKER)); arc_json_int_k(j, "drones", count_kind(E_DRONE));
    arc_json_int_k(j, "to_spawn", G.to_spawn); arc_json_int_k(j, "barrels", count_barrels()); arc_json_int_k(j, "pickups", count_pickups());
    arc_json_bool_k(j, "captured", G.captured); arc_json_bool_k(j, "god", G.god); arc_json_bool_k(j, "freeze", G.freeze);
    arc_json_arr_k(j, "list");
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.e[i].on && !G.e[i].dying) {
        const Enemy *e = &G.e[i];
        arc_json_obj(j);
        arc_json_str_k(j, "kind", KINDS[e->kind].name); arc_json_int_k(j, "hp", e->hp);
        arc_json_num_k(j, "x", e->nav.pos.x); arc_json_num_k(j, "z", e->nav.pos.z);
        arc_json_str_k(j, "state", e->age <= 30 ? "spawning" : e->windup > 0 ? (e->melee ? "punch" : "aim") : e->nav.moving ? "chase" : "idle");
        arc_json_end(j);
    }
    arc_json_end(j);
}
static int kind_of(const char *s) { return !strcmp(s, "drone") ? E_DRONE : E_WALKER; }
static int power_of(const char *s) { for (int i = 0; i < PW_KINDS; i++) if (!strcmp(s, POWERS[i].name)) return i; return -1; }
static void clear_enemies(void) { for (int i = 0; i < MAX_ENEMIES; i++) G.e[i].on = false; G.to_spawn = 0; arc_shots_clear(); }
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "look") && argc >= 1) { G.yaw = arc_wrap_angle((float)atof(argv[0]) / 57.29578f); G.pitch = argc >= 2 ? (float)atof(argv[1]) / 57.29578f : 0; return true; }
    if (!strcmp(name, "fire")) { G.cooldown = 0; fire(); return true; }
    if (!strcmp(name, "reload_gun")) { start_reload(); return true; }   /* (reload is ARC's own: assets) */
    if (!strcmp(name, "tp") && argc >= 2) { G.pos = arc_v3_make((float)atof(argv[0]), 0, (float)atof(argv[1])); arc_cam_rig_snap(&rig); return true; }
    if (!strcmp(name, "spawn_at") && argc >= 2) {   /* one enemy at (x, z), awake at once: for tests */
        add_enemy(argc >= 3 ? kind_of(argv[2]) : E_WALKER, arc_v3_make((float)atof(argv[0]), 0, (float)atof(argv[1])), true);
        if (G.phase == PHASE_BETWEEN) G.phase = PHASE_PLAY;
        return true;
    }
    if (!strcmp(name, "barrel") && argc >= 2) {
        for (int i = 0; i < MAX_BARRELS; i++) if (!G.b[i].on) { G.b[i] = (Barrel){ true, 0, arc_v3_make((float)atof(argv[0]), 0, (float)atof(argv[1])) }; break; }
        return true;
    }
    if (!strcmp(name, "power") && argc >= 1 && power_of(argv[0]) >= 0) { take_power(power_of(argv[0])); return true; }
    if (!strcmp(name, "drop") && argc >= 3 && power_of(argv[0]) >= 0) { add_drop(power_of(argv[0]), arc_v3_make((float)atof(argv[1]), 0, (float)atof(argv[2])), argc >= 4 ? (float)atof(argv[3]) : 0.5f); return true; }
    if (!strcmp(name, "wave") && argc >= 1) { clear_enemies(); start_wave(atoi(argv[0])); return true; }
    if (!strcmp(name, "clear")) { clear_enemies(); return true; }
    if (!strcmp(name, "health") && argc >= 1) { G.health = atoi(argv[0]); return true; }
    if (!strcmp(name, "ammo") && argc >= 1) { G.mag = atoi(argv[0]); if (argc >= 2) G.reserve = atoi(argv[1]); G.reload = 0; return true; }
    if (!strcmp(name, "freeze")) { G.freeze = !G.freeze; return true; }
    if (!strcmp(name, "god")) { G.god = !G.god; return true; }
    if (!strcmp(name, "restart")) { reset(); return true; }
    return false;
}
/* the state: G, then ARC's shots in flight (projectiles and tracers) */
static size_t save_state(void *buf, size_t cap) {
    int sn = arc_shots_save(NULL, 0); size_t need = sizeof G + (size_t)sn;
    if (cap >= need) { memcpy(buf, &G, sizeof G); arc_shots_save((uint8_t *)buf + sizeof G, sn); }
    return need;
}
static bool load_state(const void *buf, size_t size) {
    if (size < sizeof G) return false;
    memcpy(&G, buf, sizeof G);
    return arc_shots_load((const uint8_t *)buf + sizeof G, (int)(size - sizeof G));
}

arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "{title}", .width = 1280, .height = 720, .clear_color = 0x302820,
                      .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command,
                      .command_list = "look YAW [PITCH]|fire|reload_gun|tp X Z|spawn_at X Z [walker or drone]|barrel X Z|wave N|clear|health N|ammo MAG [RESERVE]|"
                                      "power KIND (triple blast rapid rail night damage mag)|drop KIND X Z [HEIGHT]|freeze|god|restart",
                      .save_state = save_state, .load_state = load_state,
                      .physical_keys = true };   /* WASD by position: AZERTY and QWERTZ players move with the same keys */
}
