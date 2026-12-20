/* {title} - a toy-soldier real-time strategy skirmish: Toy Box Battalion (ARC template "rts").
 *
 * Green plastic army men against tan ones, on a play rug. Workers carry bricks from the heaps of toy bricks to your
 * HQ; bricks buy more workers, a Barracks (riflemen) and a Factory (tanks). The tan army does the same and comes for
 * you in waves. Blow up the tan HQ to win; lose yours and it's over.
 *
 * Mouse: drag a box (or click) to select, right-click to order: move, attack what you click on, workers gather from
 * a brick heap or build a site you placed. CTRL + right-click attack-moves (fights whatever it meets on the way).
 * WASD / arrows / the screen edge pan, the wheel zooms, Q / E turn the camera. The panel at the bottom right trains
 * and builds (or 1-3); H jumps to your HQ; ESC cancels. Click the minimap to look there, right-click it to send the
 * selection there.
 *
 * Where things are:
 *   MAP              piles of bricks, props (toy blocks, trees, crayons) and the two bases' places, all in one table
 *                    (PILES, PROPS, START). The flow grid's blocked cells come from them and from buildings.
 *   Game G           everything in fixed pools: units (with their arc_crowd_unit in G.cu, the same index), buildings,
 *                    piles, shells in flight, the AI's state, the camera rig. save_state copies G and the flow grid.
 *   tick()           input (selection, orders, placing), units (unit_tick: orders, gathering, building, combat),
 *                    buildings (training), shells, the AI (ai_tick), then arc_crowd_update moves everyone.
 *   orders           order_move / order_attack / order_gather / order_build: the player's mouse, the agent
 *                    commands and the AI all go through them. Groups share one flow field per destination.
 *   draw()           the rug, props, piles, buildings (rising as they are built), units (animated soldiers, tanks
 *                    turned to their target), tracers and shells, selection rings, bars, the HUD and the minimap.
 *   dump()           phase, time, bricks, unit and building counts per team, buildings, piles, the AI, the camera.
 *   command()        agent commands: select, move, amove, attack_unit, attack_building, gather, stop, train,
 *                    build, bricks, spawn, ai, ai_wave, kill_hq, look_at, minimap_click, restart.
 *   arc_var          tunables: ai_on, ai_income, game_speed (unit speed), damage.
 * Grow it: more unit kinds (a row in UK[]), more buildings (BK[]), fog of war (arc_set_world_mask from what each
 * side sees), a second resource, upgrades, online play (every order already is one function call: send them with
 * arc_net_command).
 */
#include "arc.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define MAPW 96
#define MAPH 96
#define MAXU 192
#define MAXB 24
#define MAXPILE 10
#define MAXSHELL 48
#define MAXTRACE 48
#define POP_CAP 40
#define CARRY 10

enum { GREEN, TAN };
enum { K_WORKER, K_RIFLE, K_TANK, NUK };
enum { B_HQ, B_BARRACKS, B_FACTORY, NBK };
enum { O_IDLE, O_MOVE, O_AMOVE, O_ATTACK, O_GATHER, O_BUILD };
enum { PH_PLAY, PH_WON, PH_LOST };

/* units: cost, hit points, speed, radius, weapon range, sight, damage, ticks between shots, ticks to train, splash */
static const struct { const char *name, *label; int cost, hp; float speed, radius, range, sight; int damage, cool, train; float splash; } UK[NUK] = {
    { "worker", "Worker",   50,  45, 5.5f, 0.45f,  0.0f,  8.0f,  0,   0, 360, 0.0f },
    { "rifle",  "Rifleman", 50,  60, 5.5f, 0.45f,  8.0f, 11.0f,  7,  50, 420, 0.0f },
    { "tank",   "Tank",    150, 240, 4.2f, 1.05f, 11.0f, 13.0f, 30, 150, 720, 1.6f },
};
/* buildings: cost, hit points, footprint (cells a side), ticks to build (one worker), what it trains, model height */
static const struct { const char *name, *label; int cost, hp, size, build, trains; float height; } BK[NBK] = {
    { "hq",       "Command HQ", 400, 1500, 6,    0, K_WORKER,  4.2f },
    { "barracks", "Barracks",   150,  700, 5, 1200, K_RIFLE,   3.2f },
    { "factory",  "Factory",    250, 1000, 6, 1800, K_TANK,    3.8f },
};
static const uint32_t TEAM_RGB[2] = { 0x6AA84A, 0xD8B878 };   /* drawn with recolour: the plastic's hue replaced, its light and dark kept */
static const char *TEAM_NAME[2] = { "green", "tan" };

/* ---- the map: brick heaps, props, the two bases ---- */
static const struct { float x, z; } PILES[MAXPILE] = {
    { 25, 86 }, { 9, 66 },          /* green's */
    { 71, 10 }, { 87, 30 },          /* tan's */
    { 40, 57 }, { 56, 39 },          /* the middle */
    { 12, 12 }, { 84, 84 },          /* far corners */
    { 30, 30 }, { 66, 66 },
};
enum { P_BLOCKS, P_TREE, P_CRAYON, NPK };
/* props: kind, centre, yaw (0 or 90 degrees, for crayons), blocked half-size x / z (before turning) */
static const struct { int kind; float x, z; int turned; } PROPS[] = {
    { P_CRAYON, 34, 70, 0 }, { P_CRAYON, 62, 26, 0 }, { P_CRAYON, 48, 48, 1 }, { P_CRAYON, 22, 44, 1 }, { P_CRAYON, 74, 52, 1 },
    { P_BLOCKS, 44, 66, 0 }, { P_BLOCKS, 52, 30, 0 }, { P_BLOCKS, 30, 56, 0 }, { P_BLOCKS, 66, 40, 0 }, { P_BLOCKS, 18, 30, 0 },
    { P_BLOCKS, 78, 66, 0 }, { P_BLOCKS, 40, 20, 0 }, { P_BLOCKS, 56, 76, 0 },
    { P_TREE, 6, 40, 0 }, { P_TREE, 8, 46, 0 }, { P_TREE, 5, 52, 0 }, { P_TREE, 90, 44, 0 }, { P_TREE, 88, 50, 0 }, { P_TREE, 91, 56, 0 },
    { P_TREE, 38, 6, 0 }, { P_TREE, 46, 5, 0 }, { P_TREE, 52, 90, 0 }, { P_TREE, 60, 91, 0 }, { P_TREE, 20, 58, 0 }, { P_TREE, 76, 38, 0 },
    { P_TREE, 36, 40, 0 }, { P_TREE, 60, 56, 0 }, { P_TREE, 26, 18, 0 }, { P_TREE, 70, 78, 0 },
};
#define NPROPS ((int)(sizeof PROPS / sizeof PROPS[0]))
static const float PROP_HALF[NPK][2] = { { 1.0f, 1.0f }, { 0.7f, 0.7f }, { 3.6f, 0.6f } };
/* each side's HQ (lower-left cell) and where its AI puts the barracks and factory */
static const struct { int hq_x, hq_z, bar_x, bar_z, fac_x, fac_z; } START[2] = {
    { 10, 78, 20, 76, 11, 69 },
    { 80, 12, 71, 15, 80, 21 },
};

typedef struct {
    bool on; int team, kind, hp;
    int order, target, tb;       /* O_ATTACK: target unit (or -1), tb: target building (or -1) */
    int pile, site;              /* O_GATHER heap; O_BUILD building */
    int tries;                   /* arrived but not close enough: how many new spots tried (gather, build) */
    int carry, work, cool, phase;   /* bricks carried; work ticks; shot cooldown; gather / build sub-step */
    bool autoatk;                /* attacking because it saw an enemy (not ordered): gives up when far */
    arc_v3 dest; int resume;     /* attack-move destination, and whether to go back to it after a fight */
    int repath, field;           /* ticks until it asks for a new field when chasing; its own field index */
    float yaw, aim_yaw;          /* facing (soldiers) / hull and turret (tanks) */
    float anim_t, shoot_t, work_t;   /* animation clocks */
    int flash, dying, age;       /* hit flash; ticks since death (lying down); ticks alive (pop in) */
} Unit;
typedef struct {
    bool on; int team, kind, hp, x, z;   /* lower-left cell */
    int progress;                /* build ticks done (== BK.build: finished) */
    int queue[5], nq, train;     /* training queue and ticks on the front one */
    arc_v3 rally; bool has_rally;
    int flash, builders;
} Building;
typedef struct { int bricks; } Pile;
typedef struct { bool on; arc_v3 from, to; int t, dur, team, damage; float splash; } Shell;
typedef struct { arc_v3 a, b; int t; } Trace;
typedef struct {
    int phase, tick, banner;
    int bricks[2], kills[2], deposited[2];
    Unit u[MAXU]; arc_crowd_unit cu[MAXU]; int nu;
    Building b[MAXB];
    Pile pile[MAXPILE];
    Shell sh[MAXSHELL]; Trace tr[MAXTRACE];
    uint8_t sel[MAXU]; int selb;          /* selected units; selected building (-1 none) */
    int placing; arc_v3 place_at;         /* building kind being placed (-1 none) */
    bool drag; arc_v2 drag_from;
    arc_v3 ping; int ping_t; uint32_t ping_rgb;
    struct { int wave, wave_size, next_think, defend_t, first_wave; } ai;   /* first_wave: no attack before this tick */
    int alert_cool, voice_cool, msg_t; char msg[48];
    arc_cam_rig rig;
} Game;
static Game G;

static arc_flow F;
static arc_spatial S;
static float *AI_ON, *AI_INCOME, *GAME_SPEED, *DAMAGE;
static float v_ai_on, v_ai_income, v_speed, v_damage;
static arc_mesh m_unit[NUK], m_bld[NBK], m_pile, m_prop[NPK], m_rifle, m_rug, m_floor, m_ball;
static arc_anim a_unit[2]; static int clip[2][5];   /* [worker, rifle][idle, walk, act (dig / shoot), death, build] */
static int j_hand[2] = { -1, -1 };
static arc_sound s_rifle, s_cannon, s_boom, s_gather, s_build, s_select, s_fall, s_win, s_lose, s_alarm;
static arc_sound v_yes, v_move, v_ready, v_built, v_attack, v_bricks;
static arc_music music;
static const arc_crowd_desc CROWD = { .passes = 4 };

static const arc_fx FX_MUZZLE = { .life = 0.08f, .speed = 3, .speed_var = 2, .spread = 0.4f, .size = 0.18f, .size_end = 0.02f,
                                  .color = 0xFFE0A0, .color_end = 0xFF7020, .glow = 3, .additive = true, .burst = 6 };
static const arc_fx FX_BOOM = { .life = 0.45f, .life_var = 0.15f, .speed = 6, .speed_var = 2, .spread = 3.14159f, .radius = 0.4f,
                                .size = 1.2f, .size_end = 0.15f, .color = 0xFFE080, .color_end = 0xFF4010, .glow = 2.5f,
                                .additive = true, .drag = 3, .burst = 30 };
static const arc_fx FX_SMOKE = { .life = 1.6f, .life_var = 0.4f, .speed = 1.4f, .spread = 3.14159f, .radius = 0.5f, .size = 1.0f,
                                 .size_end = 2.6f, .color = 0x6A6460, .alpha = 0.55f, .gravity = { 0, 1.2f, 0 }, .drag = 1.5f,
                                 .soft = 0.3f, .burst = 10 };
static const arc_fx FX_BITS = { .life = 1.1f, .life_var = 0.3f, .speed = 6, .speed_var = 3, .spread = 1.0f, .size = 0.16f,
                                .color = 0xD04030, .gravity = { 0, -18, 0 }, .bounce = 0.4f, .spin = 8, .spin_var = 6, .burst = 14 };
static const arc_fx FX_DUST = { .life = 0.8f, .speed = 1.5f, .spread = 1.2f, .radius = 0.6f, .size = 0.5f, .size_end = 1.4f,
                                .color = 0xC8B898, .alpha = 0.5f, .gravity = { 0, 0.6f, 0 }, .drag = 2, .burst = 6 };
static const arc_fx FX_BRICK = { .life = 0.6f, .speed = 3, .speed_var = 1, .spread = 0.6f, .size = 0.14f, .color = 0xE04040,
                                 .gravity = { 0, -12, 0 }, .burst = 4 };

/* ---- helpers ---- */
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float dist2d(arc_v3 a, arc_v3 b) { float dx = a.x - b.x, dz = a.z - b.z; return arc_sqrtf(dx * dx + dz * dz); }
static arc_v3 pile_pos(int p) { return arc_v3_make(PILES[p].x, 0, PILES[p].z); }
static arc_v3 bcentre(const Building *b) { float h = (float)BK[b->kind].size * 0.5f; return arc_v3_make((float)b->x + h, 0, (float)b->z + h); }
static bool bdone(const Building *b) { return b->progress >= BK[b->kind].build; }
/* distance from p to a building's footprint (0 inside) */
static float bdist(const Building *b, arc_v3 p) {
    float s = (float)BK[b->kind].size, x0 = (float)b->x, z0 = (float)b->z;
    float cx = clampf(p.x, x0, x0 + s), cz = clampf(p.z, z0, z0 + s), dx = p.x - cx, dz = p.z - cz;
    return arc_sqrtf(dx * dx + dz * dz);
}
static bool unit_alive(int i) { return i >= 0 && i < G.nu && G.u[i].on && !G.u[i].dying; }
static int team_pop(int t) { int n = 0; for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == t) n++; for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team == t) n += G.b[k].nq; return n; }
static int find_hq(int t) { for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team == t && G.b[k].kind == B_HQ) return k; return -1; }
static int count_b(int t, int kind, bool done_only) { int n = 0; for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team == t && G.b[k].kind == kind && (!done_only || bdone(&G.b[k]))) n++; return n; }
static void say(const char *m) { snprintf(G.msg, sizeof G.msg, "%s", m); G.msg_t = 180; }
/* sounds near the camera only, quieter further away */
static void sfx(arc_sound s, arc_v3 at, float vol) {
    float d = dist2d(at, G.rig.target_now), reach = 18.0f + G.rig.zoom_now;
    if (d > reach) return;
    arc_play_var(s, vol * (1.0f - d / reach * 0.6f), 0, 0.08f);
}
static void voice(arc_sound s) { if (G.voice_cool > 0) return; arc_play(s, 0.9f, 0); G.voice_cool = 50; }

/* ---- the world: flow grid, units, buildings ---- */
static void block_building(const Building *b, bool on) {
    float s = (float)BK[b->kind].size;
    arc_flow_block_box(F, (float)b->x, (float)b->z, (float)b->x + s, (float)b->z + s, on);
}
static int add_building(int team, int kind, int x, int z, bool done) {
    for (int k = 0; k < MAXB; k++) if (!G.b[k].on) {
        Building *b = &G.b[k]; memset(b, 0, sizeof *b);
        b->on = true; b->team = team; b->kind = kind; b->x = x; b->z = z;
        b->hp = done ? BK[kind].hp : BK[kind].hp / 10; b->progress = done ? BK[kind].build : 0;
        block_building(b, true);
        return k;
    }
    return -1;
}
static bool can_place(int kind, int x, int z) {
    int s = BK[kind].size;
    if (x < 1 || z < 1 || x + s > MAPW - 1 || z + s > MAPH - 1) return false;
    for (int cz = z; cz < z + s; cz++) for (int cx = x; cx < x + s; cx++) if (arc_flow_cost(F, cx, cz) == 0) return false;
    return true;
}
static int spawn_unit(int team, int kind, arc_v3 at) {
    int i = -1;
    for (int k = 0; k < MAXU; k++) if (!G.u[k].on) { i = k; break; }
    if (i < 0) return -1;
    if (i >= G.nu) G.nu = i + 1;
    Unit *u = &G.u[i]; memset(u, 0, sizeof *u);
    u->on = true; u->team = team; u->kind = kind; u->hp = UK[kind].hp; u->target = u->tb = u->pile = u->site = -1; u->field = -1;
    u->yaw = u->aim_yaw = team == GREEN ? 2.4f : -0.7f;
    arc_crowd_unit *c = &G.cu[i]; memset(c, 0, sizeof *c);
    c->pos = at; c->hold = at; c->radius = UK[kind].radius; c->speed = UK[kind].speed * *GAME_SPEED; c->accel = 30;
    c->field = -1; c->mask = 1u << team; c->priority = (uint8_t)(kind == K_TANK ? 1 : 0);
    G.sel[i] = 0;
    return i;
}
static void free_unit(int i) {
    G.u[i].on = false; G.sel[i] = 0;
    arc_crowd_unit *c = &G.cu[i]; c->radius = 0.01f; c->mask = 0; c->field = -1; c->speed = 0;
    while (G.nu > 0 && !G.u[G.nu - 1].on) G.nu--;
}

/* ---- orders (the player, the agent commands and the AI all use these) ---- */
static void go_to(int i, arc_v3 p, float radius) {
    int f = arc_flow_field(F, p, radius);
    arc_crowd_order(G.cu, &i, 1, f); G.u[i].field = f;
}
/* walking to a building or a brick heap: the goal is the nearest cell just outside its blocked box. (A goal inside a
   blocked box is moved to some open cell and the arrival ring drawn round that, which can stop units short of it.) */
static void go_to_box(int i, float x0, float z0, float x1, float z1) {
    x0 -= 0.6f; z0 -= 0.6f; x1 += 0.6f; z1 += 0.6f;
    arc_v3 p = G.cu[i].pos, g = arc_v3_make(clampf(p.x, x0, x1), 0, clampf(p.z, z0, z1));
    if (g.x > x0 && g.x < x1 && g.z > z0 && g.z < z1) {   /* (inside: out by the nearest side) */
        float dl = g.x - x0, dr = x1 - g.x, dn = g.z - z0, df = z1 - g.z, m = dl;
        if (dr < m) m = dr;
        if (dn < m) m = dn;
        if (df < m) m = df;
        if (m == dl) g.x = x0; else if (m == dr) g.x = x1; else if (m == dn) g.z = z0; else g.z = z1;
    }
    g.x = arc_floorf(g.x) + 0.5f; g.z = arc_floorf(g.z) + 0.5f;   /* (cell centres: units coming from one side share a field) */
    go_to(i, g, 1.0f);
}
static void go_to_building(int i, const Building *b) {
    float s = (float)BK[b->kind].size;
    go_to_box(i, (float)b->x, (float)b->z, (float)b->x + s, (float)b->z + s);
}
/* workers spread round a heap: each takes its own spot on a ring (by id and the tries so far), so a queue of them
   doesn't share one goal and stop when the first arrives (group arrival) */
static void go_to_pile(int i, int p) {
    float a = (float)(i * 7 + G.u[i].tries * 3) * 0.7853982f, r = 1.9f;
    arc_v3 g = arc_v3_make(PILES[p].x + arc_cosf(a) * r, 0, PILES[p].z + arc_sinf(a) * r);
    if (arc_flow_blocked_at(F, g)) { go_to_box(i, PILES[p].x - 1.0f, PILES[p].z - 1.0f, PILES[p].x + 1.0f, PILES[p].z + 1.0f); return; }
    go_to(i, g, 0.6f);
}
static void stop_unit(int i) { arc_crowd_order(G.cu, &i, 1, -1); G.u[i].field = -1; }
static void order_move(const int *ids, int n, arc_v3 p, bool attack_move) {
    if (n <= 0) return;
    int f = arc_flow_field(F, p, 0.6f * arc_sqrtf((float)n));
    arc_crowd_order(G.cu, ids, n, f);
    for (int k = 0; k < n; k++) {
        Unit *u = &G.u[ids[k]];
        u->order = attack_move && u->kind != K_WORKER ? O_AMOVE : O_MOVE; u->dest = p; u->field = f;
        u->target = u->tb = -1; u->autoatk = false; u->resume = 0;
    }
}
static void order_attack(const int *ids, int n, int target, int tb) {
    for (int k = 0; k < n; k++) {
        Unit *u = &G.u[ids[k]];
        if (u->kind == K_WORKER) continue;
        u->order = O_ATTACK; u->target = target; u->tb = tb; u->autoatk = false; u->resume = 0; u->repath = 0;
    }
}
static int nearest_pile(arc_v3 p) {
    int best = -1; float bd = 0;
    for (int k = 0; k < MAXPILE; k++) if (G.pile[k].bricks > 0) { float d = dist2d(p, pile_pos(k)); if (best < 0 || d < bd) { best = k; bd = d; } }
    return best;
}
static void order_gather(const int *ids, int n, int pile) {
    for (int k = 0; k < n; k++) {
        Unit *u = &G.u[ids[k]]; if (u->kind != K_WORKER) continue;
        int p = pile >= 0 ? pile : nearest_pile(G.cu[ids[k]].pos);
        if (p < 0) continue;
        u->order = O_GATHER; u->pile = p; u->phase = u->carry >= CARRY ? 2 : 0; u->work = 0;
        if (u->phase == 0) go_to_pile(ids[k], p);
        else { int h = find_hq(u->team); if (h >= 0) go_to_building(ids[k], &G.b[h]); }
    }
}
static void order_build(const int *ids, int n, int site) {
    for (int k = 0; k < n; k++) {
        Unit *u = &G.u[ids[k]]; if (u->kind != K_WORKER) continue;
        u->order = O_BUILD; u->site = site; u->phase = 0;
        go_to_building(ids[k], &G.b[site]);
    }
}
static bool train(int team, int kind) {
    int best = -1;
    for (int k = 0; k < MAXB; k++) {
        Building *b = &G.b[k];
        if (!b->on || b->team != team || !bdone(b) || BK[b->kind].trains != kind || b->nq >= 5) continue;
        if (best < 0 || b->nq < G.b[best].nq) best = k;
    }
    if (best < 0) return false;
    if (G.bricks[team] < UK[kind].cost) { if (team == GREEN) { say("Not enough bricks"); voice(v_bricks); } return false; }
    if (team_pop(team) >= POP_CAP) { if (team == GREEN) say("Army is at its limit"); return false; }
    G.bricks[team] -= UK[kind].cost;
    G.b[best].queue[G.b[best].nq++] = kind;
    return true;
}
/* place a building for team at cell (x, z) and send workers (ids, or the nearest idle one) to build it */
static int place_building(int team, int kind, int x, int z, const int *ids, int n) {
    if (kind == B_HQ || !can_place(kind, x, z)) return -1;
    if (kind == B_FACTORY && !count_b(team, B_BARRACKS, true)) { if (team == GREEN) say("Needs a finished Barracks"); return -1; }
    if (G.bricks[team] < BK[kind].cost) { if (team == GREEN) { say("Not enough bricks"); voice(v_bricks); } return -1; }
    int k = add_building(team, kind, x, z, false);
    if (k < 0) return -1;
    G.bricks[team] -= BK[kind].cost;
    int w[8], nw = 0;
    for (int q = 0; q < n && nw < 8; q++) if (G.u[ids[q]].kind == K_WORKER) w[nw++] = ids[q];
    if (!nw) {   /* the nearest worker, gathering or idle */
        int best = -1; float bd = 0;
        for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == team && G.u[i].kind == K_WORKER && G.u[i].order != O_BUILD) {
            float d = dist2d(G.cu[i].pos, bcentre(&G.b[k])); if (best < 0 || d < bd) { best = i; bd = d; }
        }
        if (best >= 0) w[nw++] = best;
    }
    order_build(w, nw, k);
    return k;
}

/* ---- combat ---- */
static void kill_unit(int i, int by_team) {
    Unit *u = &G.u[i]; if (u->dying) return;
    u->dying = 1; u->hp = 0; G.sel[i] = 0;
    arc_crowd_unit *c = &G.cu[i]; c->field = -1; c->mask = 0; c->radius = 0.01f; c->speed = 0;
    if (by_team >= 0) G.kills[by_team]++;
    if (u->kind == K_TANK) { arc_fx_burst(&FX_BOOM, arc_v3_add(c->pos, arc_v3_make(0, 0.8f, 0)), arc_v3_make(0, 1, 0), 0); sfx(s_boom, c->pos, 0.9f); arc_cam_rig_shake(&G.rig, 0.25f); }
    else sfx(s_fall, c->pos, 0.6f);
}
static void destroy_building(int k) {
    Building *b = &G.b[k]; arc_v3 c = bcentre(b);
    block_building(b, false); b->on = false;
    if (G.selb == k) G.selb = -1;
    for (int n = 0; n < 3; n++) arc_fx_burst(&FX_BOOM, arc_v3_add(c, arc_v3_make((float)(n - 1) * 1.2f, 1.0f, 0)), arc_v3_make(0, 1, 0), 0);
    arc_fx_burst(&FX_SMOKE, arc_v3_add(c, arc_v3_make(0, 1, 0)), arc_v3_make(0, 1, 0), 20);
    arc_fx_burst(&FX_BITS, arc_v3_add(c, arc_v3_make(0, 1, 0)), arc_v3_make(0, 1, 0), 30);
    sfx(s_boom, c, 1.0f); arc_cam_rig_shake(&G.rig, 0.5f);
    if (b->kind == B_HQ && G.phase == PH_PLAY) {
        G.phase = b->team == TAN ? PH_WON : PH_LOST; G.banner = 0;
        arc_play(G.phase == PH_WON ? s_win : s_lose, 1.0f, 0);
        arc_event("game_over", "%s", G.phase == PH_WON ? "won" : "lost");
    }
}
static void alert(int team, arc_v3 at) {
    if (team != GREEN || G.alert_cool > 0) return;
    G.alert_cool = 600; arc_play(s_alarm, 0.6f, 0); voice(v_attack);
    G.ping = at; G.ping_t = 90; G.ping_rgb = 0xFF4030;
}
/* attacker: the unit that hit (or -1); team: whose kill it is (splash has no single attacker) */
static void hurt_unit_ex(int i, int dmg, int attacker, int team) {
    Unit *u = &G.u[i]; if (!unit_alive(i)) return;
    if (u->kind == K_TANK && attacker >= 0 && G.u[attacker].kind == K_RIFLE) dmg = dmg / 2;   /* rifles barely scratch tanks */
    u->hp -= dmg; u->flash = 6;
    if (u->hp <= 0) { kill_unit(i, team); return; }
    if (attacker >= 0 && unit_alive(attacker) && u->kind != K_WORKER && (u->order == O_IDLE || (u->order == O_MOVE && G.cu[i].arrived))) {
        u->order = O_ATTACK; u->target = attacker; u->tb = -1; u->autoatk = true; u->resume = 0;
    }
    if (attacker >= 0 && (u->kind == K_WORKER || u->order == O_IDLE)) alert(u->team, G.cu[i].pos);
}
static void hurt_unit(int i, int dmg, int attacker) { hurt_unit_ex(i, dmg, attacker, attacker >= 0 ? G.u[attacker].team : -1); }
static void hurt_building(int k, int dmg, int attacker_team) {
    Building *b = &G.b[k]; if (!b->on) return;
    b->hp -= dmg; b->flash = 6;
    if (b->hp <= 0) { if (attacker_team >= 0) G.kills[attacker_team]++; destroy_building(k); return; }
    alert(b->team, bcentre(b));
}
static void splash(arc_v3 at, float r, int dmg, int team) {
    int ids[64], n = arc_spatial_query_radius(&S, at.x, at.z, r, 1u << (1 - team), ids, 64);
    for (int q = 0; q < n && q < 64; q++) {
        float d = dist2d(at, G.cu[ids[q]].pos), f = 1.0f - 0.75f * clampf(d / r, 0, 1);
        hurt_unit_ex(ids[q], (int)((float)dmg * f), -1, team);
    }
    for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team != team && bdist(&G.b[k], at) < r) hurt_building(k, dmg, team);
}
static arc_v3 muzzle(int i) {
    const Unit *u = &G.u[i]; arc_v3 p = G.cu[i].pos;
    if (u->kind == K_TANK) return arc_v3_add(p, arc_v3_make(arc_sinf(u->aim_yaw) * 1.6f, 1.0f, arc_cosf(u->aim_yaw) * 1.6f));
    return arc_v3_add(p, arc_v3_make(arc_sinf(u->yaw) * 0.5f, 1.05f, arc_cosf(u->yaw) * 0.5f));
}
static void fire(int i, arc_v3 at, int target, int tb) {
    Unit *u = &G.u[i];
    int dmg = (int)((float)UK[u->kind].damage * *DAMAGE);
    arc_v3 m = muzzle(i);
    arc_fx_burst(&FX_MUZZLE, m, arc_v3_make(arc_sinf(u->aim_yaw), 0, arc_cosf(u->aim_yaw)), 0);
    u->shoot_t = 0;
    if (u->kind == K_TANK) {
        for (int s = 0; s < MAXSHELL; s++) if (!G.sh[s].on) {
            G.sh[s] = (Shell){ true, m, at, 0, 24, u->team, dmg, UK[K_TANK].splash }; break;
        }
        sfx(s_cannon, m, 0.8f);
        return;
    }
    for (int t = 0; t < MAXTRACE; t++) if (G.tr[t].t <= 0) { G.tr[t] = (Trace){ m, arc_v3_add(at, arc_v3_make(0, 0.8f, 0)), 6 }; break; }
    sfx(s_rifle, m, 0.45f);
    if (target >= 0) hurt_unit(target, dmg, i);
    else if (tb >= 0) hurt_building(tb, dmg / 2, u->team);
}
/* the nearest enemy unit in sight (or a building, if no unit is) */
static bool nearest_enemy_filter(int id, void *user) { (void)user; return unit_alive(id); }
static bool acquire(int i, int *target, int *tb) {
    Unit *u = &G.u[i]; arc_v3 p = G.cu[i].pos; float sight = UK[u->kind].sight;
    *target = arc_spatial_nearest(&S, p.x, p.z, sight, 1u << (1 - u->team), nearest_enemy_filter, NULL); *tb = -1;
    if (*target >= 0) return true;
    float bd = 0;
    for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team != u->team) { float d = bdist(&G.b[k], p); if (d < sight && (*tb < 0 || d < bd)) { *tb = k; bd = d; } }
    return *tb >= 0;
}
static float turn_to(float from, float to, float rate) {
    float d = to - from;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return from + clampf(d, -rate, rate);
}

/* ---- each unit's order ---- */
static void unit_tick(int i) {
    Unit *u = &G.u[i]; arc_crowd_unit *c = &G.cu[i];
    u->age++; if (u->flash > 0) u->flash--; if (u->cool > 0) u->cool--;
    c->speed = UK[u->kind].speed * *GAME_SPEED;
    float spd = arc_sqrtf(c->vel.x * c->vel.x + c->vel.z * c->vel.z);
    u->anim_t += arc_dt() * (0.4f + spd * 0.2f); u->shoot_t += arc_dt(); u->work_t += arc_dt();
    if (spd > 0.4f) u->yaw = turn_to(u->yaw, arc_atan2f(c->vel.x, c->vel.z), 0.25f);
    if (u->kind == K_TANK && u->order != O_ATTACK) u->aim_yaw = turn_to(u->aim_yaw, u->yaw, 0.06f);
    bool armed = u->kind != K_WORKER;
    switch (u->order) {
    case O_MOVE:
        if (c->arrived || c->field < 0) u->order = O_IDLE;
        break;
    case O_AMOVE:
        if ((G.tick + i) % 10 == 0) { int t, tb; if (acquire(i, &t, &tb)) { u->order = O_ATTACK; u->target = t; u->tb = tb; u->autoatk = true; u->resume = 1; u->repath = 0; } }
        if (u->order == O_AMOVE && (c->arrived || c->field < 0)) u->order = O_IDLE;
        break;
    case O_IDLE:
        if (armed && (G.tick + i) % 10 == 0) { int t, tb; if (acquire(i, &t, &tb)) { u->order = O_ATTACK; u->target = t; u->tb = tb; u->autoatk = true; u->resume = 0; u->repath = 0; u->dest = c->pos; } }
        if (u->kind == K_WORKER && (G.tick + i) % 60 == 0 && u->team == TAN) { int id = i; order_gather(&id, 1, -1); }   /* (AI workers never idle) */
        break;
    case O_ATTACK: {
        bool valid = u->target >= 0 ? unit_alive(u->target) : (u->tb >= 0 && G.b[u->tb].on);
        if (!valid) {
            if (u->resume) { int id = i; order_move(&id, 1, u->dest, true); }
            else { u->order = O_IDLE; stop_unit(i); }
            break;
        }
        arc_v3 tp = u->target >= 0 ? G.cu[u->target].pos : bcentre(&G.b[u->tb]);
        float d = u->target >= 0 ? dist2d(c->pos, tp) - G.cu[u->target].radius : bdist(&G.b[u->tb], c->pos);
        float range = UK[u->kind].range;
        if (d <= range) {
            if (c->field >= 0) stop_unit(i);
            float want = arc_atan2f(tp.x - c->pos.x, tp.z - c->pos.z);
            if (u->kind == K_TANK) u->aim_yaw = turn_to(u->aim_yaw, want, 0.08f);
            else u->yaw = u->aim_yaw = turn_to(u->yaw, want, 0.3f);
            float off = u->kind == K_TANK ? u->aim_yaw - want : 0;
            while (off > 3.14159265f) off -= 6.2831853f;
            while (off < -3.14159265f) off += 6.2831853f;
            if (u->cool == 0 && off < 0.15f && off > -0.15f) { fire(i, tp, u->target, u->tb); u->cool = UK[u->kind].cool; }
        } else if (u->autoatk && d > UK[u->kind].sight * 1.6f) {
            if (u->resume) { int id = i; order_move(&id, 1, u->dest, true); } else { u->order = O_IDLE; stop_unit(i); }
        } else if (--u->repath <= 0) {
            if (u->target >= 0) go_to(i, tp, range * 0.5f); else go_to_building(i, &G.b[u->tb]);
            u->repath = 40;
        }
    } break;
    case O_GATHER: {
        int h = find_hq(u->team);
        if (u->pile < 0 || h < 0) { u->order = O_IDLE; stop_unit(i); break; }
        if (u->phase == 0) {   /* walking to the heap */
            if (G.pile[u->pile].bricks <= 0) { int p = nearest_pile(c->pos); if (p < 0) { u->order = O_IDLE; stop_unit(i); break; } u->pile = p; go_to_pile(i, p); }
            float pd = dist2d(c->pos, pile_pos(u->pile));
            if (c->arrived && pd >= 3.0f && (G.tick + i) % 20 == 0) { u->tries++; go_to_pile(i, u->pile); }   /* (stopped short: another spot) */
            if (pd < 2.4f || (c->arrived && pd < 3.0f)) { stop_unit(i); u->phase = 1; u->work = 0; u->work_t = 0; }
        } else if (u->phase == 1) {   /* digging */
            u->yaw = turn_to(u->yaw, arc_atan2f(PILES[u->pile].x - c->pos.x, PILES[u->pile].z - c->pos.z), 0.3f);
            if (++u->work % 25 == 0) { arc_fx_burst(&FX_BRICK, arc_v3_add(pile_pos(u->pile), arc_v3_make(0, 0.6f, 0)), arc_v3_make(0, 1, 0), 0); if (u->team == GREEN) sfx(s_gather, c->pos, 0.35f); }
            if (u->work >= 110) {
                int take = G.pile[u->pile].bricks < CARRY ? G.pile[u->pile].bricks : CARRY;
                G.pile[u->pile].bricks -= take; u->carry = take; u->phase = 2;
                go_to_building(i, &G.b[h]);
            }
        } else {   /* carrying back */
            if (c->arrived && bdist(&G.b[h], c->pos) >= 3.0f && (G.tick + i) % 20 == 0) go_to_building(i, &G.b[h]);
            if (bdist(&G.b[h], c->pos) < 1.8f || (c->arrived && bdist(&G.b[h], c->pos) < 3.0f)) {
                int got = u->team == TAN ? (int)((float)u->carry * *AI_INCOME + 0.5f) : u->carry;
                G.bricks[u->team] += got; G.deposited[u->team] += got;
                if (u->team == GREEN) { char t[16]; snprintf(t, sizeof t, "+%d", got); arc_popup_text(arc_v3_add(c->pos, arc_v3_make(0, 1.8f, 0)), 0xFFE060, 1.5f, t); }
                u->carry = 0; u->phase = 0;
                if (G.pile[u->pile].bricks <= 0) { int p = nearest_pile(c->pos); if (p < 0) { u->order = O_IDLE; stop_unit(i); break; } u->pile = p; }
                go_to_pile(i, u->pile);
            }
        }
    } break;
    case O_BUILD: {
        Building *b = u->site >= 0 ? &G.b[u->site] : NULL;
        if (!b || !b->on || bdone(b)) { u->order = O_IDLE; stop_unit(i); if (u->team == TAN) { int id = i; order_gather(&id, 1, -1); } break; }
        if (c->arrived && bdist(b, c->pos) >= 3.0f && (G.tick + i) % 20 == 0) go_to_building(i, b);
        if (bdist(b, c->pos) < 1.8f || (c->arrived && bdist(b, c->pos) < 3.0f)) {
            if (c->field >= 0) stop_unit(i);
            u->yaw = turn_to(u->yaw, arc_atan2f(bcentre(b).x - c->pos.x, bcentre(b).z - c->pos.z), 0.3f);
            u->phase = 1;
            if (b->builders < 3) {
                b->builders++; b->progress++;
                int hp_step = BK[b->kind].hp * 9 / 10 / BK[b->kind].build; b->hp += hp_step > 0 ? hp_step : 1;
                if (b->hp > BK[b->kind].hp) b->hp = BK[b->kind].hp;
                if (b->progress % 30 == 0) { arc_fx_burst(&FX_DUST, arc_v3_add(c->pos, arc_v3_make(0, 0.3f, 0)), arc_v3_make(0, 1, 0), 0); if (b->team == GREEN) sfx(s_build, c->pos, 0.25f); }
                if (bdone(b)) { if (b->team == GREEN) { voice(v_built); say("Construction complete"); } arc_fx_burst(&FX_DUST, bcentre(b), arc_v3_make(0, 1, 0), 30); }
            }
        }
    } break;
    }
}
static void building_tick(int k) {
    Building *b = &G.b[k];
    if (b->flash > 0) b->flash--;
    b->builders = 0;
    if (!bdone(b)) return;
    if (b->hp < BK[b->kind].hp * 2 / 5 && (G.tick + k * 7) % 20 == 0) arc_fx_burst(&FX_SMOKE, arc_v3_add(bcentre(b), arc_v3_make(0, BK[b->kind].height * 0.7f, 0)), arc_v3_make(0, 1, 0), 2);
    if (!b->nq) return;
    if (++b->train < UK[b->queue[0]].train) return;
    /* out the door toward the rally point (or the side facing the map's middle) */
    arc_v3 c = bcentre(b), to = b->has_rally ? b->rally : arc_v3_make((float)MAPW * 0.5f, 0, (float)MAPH * 0.5f);
    float dx = to.x - c.x, dz = to.z - c.z, l = arc_sqrtf(dx * dx + dz * dz); if (l < 0.01f) { dx = 1; dz = 0; l = 1; }
    float out = (float)BK[b->kind].size * 0.5f + 1.2f;
    int i = spawn_unit(b->team, b->queue[0], arc_v3_make(c.x + dx / l * out, 0, c.z + dz / l * out));
    if (i < 0) { b->train = UK[b->queue[0]].train; return; }   /* (no room: try again next tick) */
    for (int q = 1; q < b->nq; q++) b->queue[q - 1] = b->queue[q];
    b->nq--; b->train = 0;
    if (b->team == GREEN) voice(v_ready);
    if (b->has_rally) {
        int pile = -1; for (int p = 0; p < MAXPILE; p++) if (G.pile[p].bricks > 0 && dist2d(b->rally, pile_pos(p)) < 3.0f) pile = p;
        if (G.u[i].kind == K_WORKER && pile >= 0) order_gather(&i, 1, pile); else order_move(&i, 1, b->rally, true);
    } else if (G.u[i].kind == K_WORKER) order_gather(&i, 1, -1);
}
static void shells_tick(void) {
    for (int s = 0; s < MAXSHELL; s++) {
        Shell *h = &G.sh[s]; if (!h->on) continue;
        if (++h->t < h->dur) continue;
        h->on = false;
        arc_fx_burst(&FX_BOOM, arc_v3_add(h->to, arc_v3_make(0, 0.5f, 0)), arc_v3_make(0, 1, 0), 20);
        arc_fx_burst(&FX_SMOKE, arc_v3_add(h->to, arc_v3_make(0, 0.5f, 0)), arc_v3_make(0, 1, 0), 5);
        sfx(s_boom, h->to, 0.7f);
        if (dist2d(h->to, G.rig.target_now) < G.rig.zoom_now) arc_cam_rig_shake(&G.rig, 0.12f);
        splash(h->to, h->splash, h->damage, h->team);
    }
    for (int t = 0; t < MAXTRACE; t++) if (G.tr[t].t > 0) G.tr[t].t--;
}

/* ---- the tan AI: gather, build, train, and attack in waves that grow ---- */
static void ai_tick(void) {
    const int T = TAN;
    if (*AI_ON < 0.5f || G.phase != PH_PLAY || G.tick < G.ai.next_think) return;
    G.ai.next_think = G.tick + 30;
    int h = find_hq(T); if (h < 0) return;
    int workers = 0, army = 0, idle_army[MAXU], nidle = 0, idle_w[MAXU], nw = 0;
    for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == T) {
        if (G.u[i].kind == K_WORKER) { workers++; if (G.u[i].order == O_IDLE) idle_w[nw++] = i; }
        else { army++; if (G.u[i].order == O_IDLE || (G.u[i].order == O_MOVE && G.cu[i].arrived)) idle_army[nidle++] = i; }
    }
    for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == T) for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team == T) for (int q = 0; q < G.b[k].nq; q++) if (G.b[k].queue[q] == K_WORKER) workers++;
    if (nw) order_gather(idle_w, nw, -1);
    if (workers < 7 && !G.b[h].nq) train(T, K_WORKER);
    bool enough = army >= G.ai.wave_size + 4;   /* the next wave and a few to guard home: no hoarding */
    /* buildings at their places, then builders for any site without one */
    if (!count_b(T, B_BARRACKS, false) && G.bricks[T] >= BK[B_BARRACKS].cost) place_building(T, B_BARRACKS, START[T].bar_x, START[T].bar_z, NULL, 0);
    if (count_b(T, B_BARRACKS, true) && !count_b(T, B_FACTORY, false) && G.bricks[T] >= BK[B_FACTORY].cost && G.tick > 60 * 150)
        place_building(T, B_FACTORY, START[T].fac_x, START[T].fac_z, NULL, 0);
    for (int k = 0; k < MAXB; k++) if (G.b[k].on && G.b[k].team == T && !bdone(&G.b[k])) {
        bool has = false; for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].order == O_BUILD && G.u[i].site == k) has = true;
        if (!has) { int best = -1; float bd = 0; for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == T && G.u[i].kind == K_WORKER) { float d = dist2d(G.cu[i].pos, bcentre(&G.b[k])); if (best < 0 || d < bd) { best = i; bd = d; } } if (best >= 0) order_build(&best, 1, k); }
    }
    bool saving = count_b(T, B_BARRACKS, true) && !count_b(T, B_FACTORY, false) && G.tick > 60 * 150;
    for (int k = 0; k < MAXB; k++) {
        Building *b = &G.b[k]; if (!b->on || b->team != T || !bdone(b)) continue;
        if (enough) break;
        if (b->kind == B_BARRACKS && b->nq < 2 && G.bricks[T] >= UK[K_RIFLE].cost + (saving ? BK[B_FACTORY].cost : 0)) train(T, K_RIFLE);
        if (b->kind == B_FACTORY && b->nq < 1 && G.bricks[T] >= UK[K_TANK].cost) train(T, K_TANK);
    }
    /* defend: green units near the base draw the idle army */
    arc_v3 home = bcentre(&G.b[h]);
    int intruder = arc_spatial_nearest(&S, home.x, home.z, 24.0f, 1u << GREEN, nearest_enemy_filter, NULL);
    if (intruder >= 0 && nidle) { order_move(idle_army, nidle, G.cu[intruder].pos, true); return; }
    /* attack when the idle army is big enough; each wave asks for more */
    if (nidle >= G.ai.wave_size && G.tick >= G.ai.first_wave) {
        int gh = find_hq(GREEN);
        arc_v3 to = gh >= 0 ? bcentre(&G.b[gh]) : arc_v3_make(16, 0, 80);
        int send = nidle < G.ai.wave_size ? nidle : G.ai.wave_size;   /* the rest stay home and defend */
        order_move(idle_army, send, to, true);
        G.ai.wave++; G.ai.wave_size += 3; G.ai.first_wave = G.tick + 60 * 60;   /* (a minute at least between waves) */
        arc_event("ai_wave", "%d,%d", G.ai.wave, send);
    }
}

/* ---- the player's mouse and keys ---- */
static arc_camera camera(void) { return arc_cam_rig_camera(&G.rig); }
static bool ground_at(arc_v2 px, arc_v3 *p) {
    arc_camera cam = camera(); arc_v3 o, d;
    arc_camera_ray(&cam, (float)arc_width(), (float)arc_height(), px, &o, &d);
    if (d.y > -1e-4f) return false;
    float t = -o.y / d.y; *p = arc_v3_add(o, arc_v3_scale(d, t)); return true;
}
static void minimap_rect(float *x, float *y, float *w, float *h) { *w = 190; *h = 190; *x = 12; *y = (float)arc_height() - 202; }
static arc_minimap minimap(const arc_v3 *dots, const uint32_t *rgb, int n) {
    return (arc_minimap){ .x0 = 0, .z0 = 0, .x1 = (float)MAPW, .z1 = (float)MAPH, .dots = dots, .dot_rgb = rgb, .ndots = n, .dot_px = 3, .rig = &G.rig };
}
static bool minimap_at(arc_v2 px, arc_v3 *w) {
    float x, y, mw, mh; minimap_rect(&x, &y, &mw, &mh);
    arc_minimap m = minimap(NULL, NULL, 0);
    return arc_minimap_to_world(&m, x, y, mw, mh, px, w);
}
static int selected(int *ids) { int n = 0; for (int i = 0; i < G.nu; i++) if (G.sel[i] && unit_alive(i)) ids[n++] = i; return n; }
static int building_at(arc_v3 p) { for (int k = 0; k < MAXB; k++) if (G.b[k].on && bdist(&G.b[k], p) < 0.01f) return k; return -1; }
static int pile_at(arc_v3 p) { for (int k = 0; k < MAXPILE; k++) if (G.pile[k].bricks > 0 && dist2d(p, pile_pos(k)) < 2.0f) return k; return -1; }
static void look_at(float x, float z) { G.rig.target.x = x; G.rig.target.z = z; }
static void place_cell(arc_v3 p, int kind, int *x, int *z) { int s = BK[kind].size; *x = (int)(p.x - (float)s * 0.5f + 0.5f); *z = (int)(p.z - (float)s * 0.5f + 0.5f); }
/* positions and radii of one team's living units, for the selection helpers */
static int team_points(int team, arc_v3 *pos, float *rad, int *map) {
    int n = 0;
    for (int i = 0; i < G.nu; i++) if (unit_alive(i) && (team < 0 || G.u[i].team == team)) { pos[n] = G.cu[i].pos; pos[n].y += 0.6f; rad[n] = G.cu[i].radius + 0.2f; map[n++] = i; }
    return n;
}
static void select_click(arc_v2 a, arc_v2 b) {
    arc_camera cam = camera();
    static arc_v3 pos[MAXU]; static float rad[MAXU]; static int map[MAXU], out[MAXU];
    memset(G.sel, 0, sizeof G.sel); G.selb = -1;
    float dx = b.x - a.x, dy = b.y - a.y;
    if (dx * dx + dy * dy < 25) {   /* a click: one unit, or a building */
        int n = team_points(GREEN, pos, rad, map);
        int k = arc_select_pick_ex(&cam, (float)arc_width(), (float)arc_height(), b, pos, rad, n);
        if (k >= 0) { G.sel[map[k]] = 1; sfx(s_select, G.cu[map[k]].pos, 0.5f); return; }
        arc_v3 g; if (ground_at(b, &g)) { int bk = building_at(g); if (bk >= 0 && G.b[bk].team == GREEN) { G.selb = bk; sfx(s_select, g, 0.5f); } }
        return;
    }
    int n = team_points(GREEN, pos, rad, map);
    int k = arc_select_box_ex(&cam, (float)arc_width(), (float)arc_height(), a, b, pos, rad, n, out, MAXU);
    bool armed = false;
    for (int q = 0; q < k && q < MAXU; q++) if (G.u[map[out[q]]].kind != K_WORKER) armed = true;
    for (int q = 0; q < k && q < MAXU; q++) if (!armed || G.u[map[out[q]]].kind != K_WORKER) G.sel[map[out[q]]] = 1;   /* soldiers first */
    if (k) { arc_play(s_select, 0.5f, 0); voice(v_yes); }
}
static void command_at(arc_v2 px, bool attack_move) {
    int ids[MAXU], n = selected(ids);
    arc_v3 g;
    bool on_map = minimap_at(px, &g);
    if (!on_map && !ground_at(px, &g)) return;
    if (G.selb >= 0 && !n) { G.b[G.selb].rally = g; G.b[G.selb].has_rally = true; G.ping = g; G.ping_t = 40; G.ping_rgb = 0xFFFFFF; return; }
    if (!n) return;
    if (!on_map) {
        arc_camera cam = camera();
        static arc_v3 pos[MAXU]; static float rad[MAXU]; static int map[MAXU];
        int en = team_points(TAN, pos, rad, map);
        int k = arc_select_pick_ex(&cam, (float)arc_width(), (float)arc_height(), px, pos, rad, en);
        if (k >= 0) { order_attack(ids, n, map[k], -1); G.ping = G.cu[map[k]].pos; G.ping_t = 40; G.ping_rgb = 0xFF4030; voice(v_yes); return; }
        int bk = building_at(g);
        if (bk >= 0 && G.b[bk].team == TAN) { order_attack(ids, n, -1, bk); G.ping = g; G.ping_t = 40; G.ping_rgb = 0xFF4030; voice(v_yes); return; }
        if (bk >= 0 && G.b[bk].team == GREEN && !bdone(&G.b[bk])) { order_build(ids, n, bk); voice(v_yes); return; }
        int p = pile_at(g);
        if (p >= 0) {
            int w[MAXU], nw = 0, o[MAXU], no = 0;
            for (int q = 0; q < n; q++) { if (G.u[ids[q]].kind == K_WORKER) w[nw++] = ids[q]; else o[no++] = ids[q]; }
            order_gather(w, nw, p); order_move(o, no, g, false);
            G.ping = pile_pos(p); G.ping_t = 40; G.ping_rgb = 0xFFE060; voice(v_yes); return;
        }
    }
    order_move(ids, n, g, attack_move);
    G.ping = g; G.ping_t = 40; G.ping_rgb = attack_move ? 0xFF8040 : 0x60FF60;
    voice(v_move);
}
static void panel_tick(void);
static void input_tick(void) {
    arc_ui_scale_auto(1280, 720, 0.75f, 3);
    panel_tick();
    bool ui = arc_ui_wants_mouse();
    arc_v2 m = arc_mouse();
    if (G.placing >= 0) {
        arc_v3 g; if (ground_at(m, &g)) G.place_at = g;
        if (arc_key_pressed(ARC_KEY_ESCAPE) || arc_key_pressed(ARC_MOUSE_RIGHT)) G.placing = -1;
        else if (!ui && arc_key_pressed(ARC_MOUSE_LEFT)) {
            int x, z, ids[MAXU], n = selected(ids); place_cell(G.place_at, G.placing, &x, &z);
            if (place_building(GREEN, G.placing, x, z, ids, n) >= 0) { voice(v_yes); G.placing = -1; }
            else if (!can_place(G.placing, x, z)) say("Can't build there");
        }
        return;
    }
    if (arc_key_pressed(ARC_KEY_ESCAPE)) { memset(G.sel, 0, sizeof G.sel); G.selb = -1; }
    if (arc_key_pressed(ARC_KEY_H)) { int h = find_hq(GREEN); if (h >= 0) { look_at(bcentre(&G.b[h]).x, bcentre(&G.b[h]).z); memset(G.sel, 0, sizeof G.sel); G.selb = h; } }
    arc_v3 w;
    if (!ui && arc_key_pressed(ARC_MOUSE_LEFT)) {
        if (minimap_at(m, &w)) look_at(w.x, w.z);
        else { G.drag = true; G.drag_from = m; }
    }
    if (G.drag && arc_key_released(ARC_MOUSE_LEFT)) { G.drag = false; select_click(G.drag_from, m); }
    if (!ui && arc_key_pressed(ARC_MOUSE_RIGHT)) command_at(m, arc_key_down(ARC_KEY_CTRL));
}

/* ---- the command panel (bottom right): what the selection can do ---- */
static void panel_button(const char *label, bool ok, arc_key hotkey, int action);
static int g_panel_action;
static void panel_tick(void) {
    g_panel_action = 0;
    if (G.phase != PH_PLAY) {
        arc_ui_begin_anchored("##over", ARC_ANCHOR_CENTER, 0, 60, 360, 0);
        arc_ui_label(G.phase == PH_WON ? "VICTORY! The tan HQ is rubble." : "DEFEAT. Your HQ has fallen.");
        if (arc_ui_button("Play again")) g_panel_action = 99;
        arc_ui_end();
        return;
    }
    int ids[MAXU], n = selected(ids), nw = 0, na = 0;
    for (int q = 0; q < n; q++) { if (G.u[ids[q]].kind == K_WORKER) nw++; else na++; }
    if (!n && G.selb < 0) return;
    arc_ui_begin_anchored("##orders", ARC_ANCHOR_BOTTOM_RIGHT, 12, 12, 250, 0);
    if (G.selb >= 0) {
        Building *b = &G.b[G.selb];
        arc_ui_labelf("%s  %d / %d", BK[b->kind].label, b->hp, BK[b->kind].hp);
        if (!bdone(b)) arc_ui_progress((float)b->progress / (float)BK[b->kind].build, "Building");
        else {
            int k = BK[b->kind].trains; char t[48]; snprintf(t, sizeof t, "1  %s (%d)", UK[k].label, UK[k].cost);
            panel_button(t, G.bricks[GREEN] >= UK[k].cost, ARC_KEY_1, 10 + k);
            if (b->nq) arc_ui_progress((float)b->train / (float)UK[b->queue[0]].train, b->nq > 1 ? "Training (more queued)" : "Training");
            arc_ui_label("Right-click: rally point");
        }
    } else {
        arc_ui_labelf("%d selected", n);
        if (nw && !na) {
            char t[48];
            snprintf(t, sizeof t, "1  Barracks (%d)", BK[B_BARRACKS].cost); panel_button(t, G.bricks[GREEN] >= BK[B_BARRACKS].cost, ARC_KEY_1, 20 + B_BARRACKS);
            snprintf(t, sizeof t, "2  Factory (%d)", BK[B_FACTORY].cost); panel_button(t, G.bricks[GREEN] >= BK[B_FACTORY].cost && count_b(GREEN, B_BARRACKS, true), ARC_KEY_2, 20 + B_FACTORY);
            panel_button("3  Gather", true, ARC_KEY_3, 30);
        } else panel_button("1  Stop", true, ARC_KEY_1, 31);
    }
    arc_ui_end();
}
static void panel_button(const char *label, bool ok, arc_key hotkey, int action) {
    if (arc_ui_button_ex(label, ok) || (ok && arc_key_pressed(hotkey))) g_panel_action = action;
}
static void panel_apply(void) {
    int a = g_panel_action, ids[MAXU], n = selected(ids);
    if (a >= 10 && a < 10 + NUK) { if (train(GREEN, a - 10)) voice(v_yes); }
    else if (a >= 20 && a < 20 + NBK) G.placing = a - 20;
    else if (a == 30) order_gather(ids, n, -1);
    else if (a == 31) for (int q = 0; q < n; q++) { G.u[ids[q]].order = O_IDLE; stop_unit(ids[q]); }
}

/* ---- set-up ---- */
static void new_game(void) {
    if (F.id) arc_flow_destroy(F);
    F = arc_flow_create(MAPW, MAPH, arc_v3_make(0, 0, 0), 1.0f, 64);
    memset(&G, 0, sizeof G);
    G.selb = -1; G.placing = -1; G.ai.wave_size = 6; G.ai.first_wave = 60 * 210;
    for (int p = 0; p < MAXPILE; p++) { G.pile[p].bricks = 600; arc_flow_block_box(F, PILES[p].x - 1.0f, PILES[p].z - 1.0f, PILES[p].x + 1.0f, PILES[p].z + 1.0f, true); }
    for (int k = 0; k < NPROPS; k++) {
        float hx = PROP_HALF[PROPS[k].kind][0], hz = PROP_HALF[PROPS[k].kind][1];
        if (PROPS[k].turned) { float t = hx; hx = hz; hz = t; }
        arc_flow_block_box(F, PROPS[k].x - hx, PROPS[k].z - hz, PROPS[k].x + hx, PROPS[k].z + hz, true);
    }
    for (int t = 0; t < 2; t++) {
        int h = add_building(t, B_HQ, START[t].hq_x, START[t].hq_z, true);
        arc_v3 c = bcentre(&G.b[h]);
        G.bricks[t] = 150;
        for (int w = 0; w < 4; w++) {
            float a = (float)w * 0.5f + (t == GREEN ? -0.3f : 2.8f);
            int i = spawn_unit(t, K_WORKER, arc_v3_make(c.x + arc_sinf(a) * 5.0f, 0, c.z + arc_cosf(a) * 5.0f));
            order_gather(&i, 1, t == GREEN ? 0 : 2);
        }
    }
    int h = find_hq(GREEN);
    G.rig = (arc_cam_rig){ .kind = ARC_RIG_RTS, .yaw = 3.14159265f, .follow_lag = 0.12f, .zoom = 30, .zoom_min = 10, .zoom_max = 70,
                           .bounds = { 4, 4, (float)MAPW - 4, (float)MAPH - 4 }, .has_bounds = true, .zfar = 400 };
    G.rig.target = arc_v3_add(bcentre(&G.b[h]), arc_v3_make(8, 0, -6));
}
static void init(void) {
    AI_ON = arc_var("ai_on", &v_ai_on, 1); AI_INCOME = arc_var("ai_income", &v_ai_income, 1);
    GAME_SPEED = arc_var("game_speed", &v_speed, 1); DAMAGE = arc_var("damage", &v_damage, 1);
    arc_spatial_init(&S, arc_perm(), MAXU, 4.0f, 0, 0, (float)MAPW, (float)MAPH);
    static const char *UNIT_FILES[NUK] = { "assets/meshes/worker.arcm", "assets/meshes/rifleman.arcm", "assets/meshes/tank.arcm" };
    static const char *BLD_FILES[NBK] = { "assets/meshes/hq.arcm", "assets/meshes/barracks.arcm", "assets/meshes/factory.arcm" };
    static const char *PROP_FILES[NPK] = { "assets/meshes/blocks.arcm", "assets/meshes/tree.arcm", "assets/meshes/crayon.arcm" };
    for (int k = 0; k < NUK; k++) { m_unit[k] = arc_mesh_load(UNIT_FILES[k]); arc_mesh_set_name(m_unit[k], UK[k].name); }
    for (int k = 0; k < NBK; k++) { m_bld[k] = arc_mesh_load(BLD_FILES[k]); arc_mesh_set_name(m_bld[k], BK[k].name); }
    for (int k = 0; k < NPK; k++) m_prop[k] = arc_mesh_load(PROP_FILES[k]);
    arc_mesh_set_name(m_prop[P_BLOCKS], "blocks"); arc_mesh_set_name(m_prop[P_TREE], "tree"); arc_mesh_set_name(m_prop[P_CRAYON], "crayon");
    m_pile = arc_mesh_load("assets/meshes/bricks.arcm"); arc_mesh_set_name(m_pile, "bricks");
    m_rifle = arc_mesh_load("assets/meshes/rifle.arcm"); arc_mesh_set_name(m_rifle, "rifle");
    a_unit[0] = arc_anim_load("assets/meshes/worker.arca"); a_unit[1] = arc_anim_load("assets/meshes/rifleman.arca");
    static const char *CLIPS[2][5] = { { "idle", "walk", "dig", "death", "build" }, { "idle", "walk", "shoot", "death", "shoot" } };
    for (int a = 0; a < 2; a++) for (int c = 0; c < 5; c++) clip[a][c] = arc_anim_find(a_unit[a], CLIPS[a][c]);
    j_hand[1] = arc_anim_joint(a_unit[1], "mixamorig:RightHand");
    m_rug = arc_mesh_plane(0xFFFFFF, 1, 0xFFFFFF); arc_mesh_set_name(m_rug, "rug");
    arc_mesh_set_texture(m_rug, arc_texture_load_ex("assets/textures/rug.jpg", ARC_TEX_MESH));
    m_floor = arc_mesh_plane(0x8A6242, 24, 0x7E583A); arc_mesh_set_name(m_floor, "floor");
    m_ball = arc_mesh_sphere(0xFFFFFF, 10); arc_mesh_set_name(m_ball, "shell");
    s_rifle = arc_sound_load("assets/sfx/rifle.mp3"); s_cannon = arc_sound_load("assets/sfx/cannon.mp3");
    s_boom = arc_sound_load("assets/sfx/boom.mp3"); s_gather = arc_sound_load("assets/sfx/gather.mp3");
    s_build = arc_sound_load("assets/sfx/build.mp3"); s_select = arc_sound_load("assets/sfx/select.mp3");
    s_fall = arc_sound_load("assets/sfx/fall.mp3"); s_win = arc_sound_load("assets/sfx/victory.mp3");
    s_lose = arc_sound_load("assets/sfx/defeat.mp3"); s_alarm = arc_sound_load("assets/sfx/alarm.mp3");
    v_yes = arc_sound_load("assets/sfx/vo_yes.mp3"); v_move = arc_sound_load("assets/sfx/vo_move.mp3");
    v_ready = arc_sound_load("assets/sfx/vo_ready.mp3"); v_built = arc_sound_load("assets/sfx/vo_built.mp3");
    v_attack = arc_sound_load("assets/sfx/vo_attack.mp3"); v_bricks = arc_sound_load("assets/sfx/vo_bricks.mp3");
    music = arc_music_load("assets/music/music.opus"); arc_music_set_volume(music, 0.35f); arc_music_play(music, true);
    new_game();
}

static void tick(void) {
    float dt = arc_dt();
    G.tick++;
    if (G.alert_cool > 0) G.alert_cool--;
    if (G.voice_cool > 0) G.voice_cool--;
    if (G.msg_t > 0) G.msg_t--;
    if (G.ping_t > 0) G.ping_t--;
    G.banner++;
    input_tick();
    panel_apply();
    if (g_panel_action == 99) { new_game(); return; }
    arc_cam_rig_rts_input(&G.rig, dt);
    arc_cam_rig_update(&G.rig, dt);
    /* the spatial hash of living units, for targets and splash (arc_crowd_update refills it for itself) */
    arc_spatial_clear(&S);
    for (int i = 0; i < G.nu; i++) if (unit_alive(i)) arc_spatial_insert(&S, i, G.cu[i].pos.x, G.cu[i].pos.z, G.cu[i].radius, 1u << G.u[i].team);
    if (G.phase == PH_PLAY) {
        for (int i = 0; i < G.nu; i++) if (unit_alive(i)) unit_tick(i);
        for (int k = 0; k < MAXB; k++) if (G.b[k].on) building_tick(k);
        shells_tick();
        ai_tick();
    }
    for (int i = 0; i < G.nu; i++) if (G.u[i].on && G.u[i].dying && ++G.u[i].dying > 150) free_unit(i);
    arc_crowd_update(G.cu, G.nu, F, &S, &CROWD, dt);
}

/* ---- drawing ---- */
static void draw_soldier(int i, uint32_t tint, const arc_mesh_style *base) {
    const Unit *u = &G.u[i]; const arc_crowd_unit *c = &G.cu[i];
    int a = u->kind == K_WORKER ? 0 : 1;
    float spd = arc_sqrtf(c->vel.x * c->vel.x + c->vel.z * c->vel.z), w = clampf(spd / 3.0f, 0, 1);
    arc_anim_layer L[3]; int n = 0;
    if (u->dying) L[n++] = (arc_anim_layer){ clip[a][3], (float)u->dying / 60.0f, 1, false };
    else if (a == 0 && u->order == O_GATHER && u->phase == 1) L[n++] = (arc_anim_layer){ clip[a][2], u->work_t, 1, true };
    else if (a == 0 && u->order == O_BUILD && u->phase == 1) L[n++] = (arc_anim_layer){ clip[a][clip[a][4] >= 0 ? 4 : 2], u->work_t, 1, true };
    else if (a == 1 && u->order == O_ATTACK && spd < 0.5f) L[n++] = (arc_anim_layer){ clip[a][2], u->shoot_t + 1.0f, 1, true };
    else { L[n++] = (arc_anim_layer){ clip[a][0], u->anim_t, 1.0f - w + 0.001f, true }; L[n++] = (arc_anim_layer){ clip[a][1], u->anim_t * 1.6f, w, true }; }
    float pop = u->age < 18 ? arc_ease_out_back((float)u->age / 18.0f) : 1.0f;
    float sink = u->dying > 100 ? (float)(u->dying - 100) / 50.0f * 0.6f : 0;
    arc_m4 model = arc_m4_trs_y(arc_v3_make(c->pos.x, c->pos.y - sink, c->pos.z), u->yaw, arc_v3_make(pop, pop, pop));
    static arc_pose pose; arc_anim_pose(a_unit[a], L, n, &pose);
    arc_mesh_style st = *base; st.tint = tint;
    st.whiten = u->flash > 0 ? 0.4f : 0;
    arc_draw_mesh_posed_styled(m_unit[u->kind], model, a_unit[a], &pose, &st);
    if (a == 1 && j_hand[1] >= 0) {   /* the rifle in his right hand */
        arc_m4 hand = arc_m4_mul(model, arc_pose_joint(&pose, j_hand[1]));
        arc_m4 grip = arc_m4_mul(hand, arc_m4_mul(arc_m4_translate(arc_v3_make(0, 0.08f, 0.02f)), arc_m4_rotate_x(-1.5707963f)));
        arc_draw_mesh_styled(m_rifle, grip, &st);
    }
}
static void draw_tank(int i, uint32_t tint, const arc_mesh_style *base) {
    const Unit *u = &G.u[i]; const arc_crowd_unit *c = &G.cu[i];
    float pop = u->age < 18 ? arc_ease_out_back((float)u->age / 18.0f) : 1.0f;
    float tilt = u->dying ? clampf((float)u->dying / 30.0f, 0, 1) * 0.5f : 0;
    float kick = u->shoot_t < 0.15f ? (0.15f - u->shoot_t) * 2.0f : 0;   /* recoil */
    arc_m4 model = arc_m4_mul(arc_m4_trs_y(arc_v3_add(c->pos, arc_v3_make(-arc_sinf(u->aim_yaw) * kick, 0, -arc_cosf(u->aim_yaw) * kick)), u->order == O_ATTACK ? u->aim_yaw : u->yaw, arc_v3_make(pop, pop, pop)), arc_m4_rotate_z(tilt));
    arc_mesh_style st = *base; st.tint = tint; st.whiten = u->flash > 0 ? 0.4f : 0; st.charred = u->dying ? 0.8f : 0;
    arc_draw_mesh_styled(m_unit[K_TANK], model, &st);
}
static void draw(float alpha) {
    (void)alpha;
    arc_camera cam = camera(); arc_set_camera(&cam);
    arc_set_sky_ex(0xF2E6D2, 0xE8D4B8, 0x4A3424);
    arc_set_fog(0xE0CDB0, 90, 240);
    arc_set_light(arc_v3_make(-0.35f, 1, 0.45f), 0xFFF0DC, 0x5A5048);
    arc_set_shadows(G.rig.target_now, 14.0f + G.rig.zoom_now * 0.9f, 2048);
    /* the room's floor, the rug */
    arc_draw_mesh_styled(m_floor, arc_m4_trs_y(arc_v3_make((float)MAPW * 0.5f, -0.05f, (float)MAPH * 0.5f), 0, arc_v3_make(400, 1, 400)), &(arc_mesh_style){ .uv_scale = 1 });
    arc_draw_mesh_styled(m_rug, arc_m4_trs_y(arc_v3_make((float)MAPW * 0.5f, 0, (float)MAPH * 0.5f), 0, arc_v3_make((float)MAPW, 1, (float)MAPH)), &(arc_mesh_style){ .uv_scale = 8 });
    static const float PROP_SCALE[NPK] = { 1, 1, 1 };
    for (int k = 0; k < NPROPS; k++) {
        float yaw = PROPS[k].turned ? 1.5707963f : 0, s = PROP_SCALE[PROPS[k].kind];
        if (PROPS[k].kind == P_TREE) yaw = (float)(k * 37 % 360) * 0.0174533f;
        if (PROPS[k].kind == P_BLOCKS) yaw = (float)(k * 53 % 90) * 0.0174533f - 0.4f;
        arc_draw_mesh(m_prop[PROPS[k].kind], arc_m4_trs_y(arc_v3_make(PROPS[k].x, 0, PROPS[k].z), yaw, arc_v3_make(s, s, s)), 0xFFFFFF);
    }
    for (int p = 0; p < MAXPILE; p++) {
        if (G.pile[p].bricks <= 0) continue;
        float s = 0.45f + 0.55f * (float)G.pile[p].bricks / 600.0f;
        arc_draw_mesh(m_pile, arc_m4_trs_y(pile_pos(p), (float)p * 1.3f, arc_v3_make(s, s, s)), 0xFFFFFF);
    }
    /* buildings: rising from the rug while built */
    for (int k = 0; k < MAXB; k++) {
        const Building *b = &G.b[k]; if (!b->on) continue;
        float f = bdone(b) ? 1.0f : 0.15f + 0.85f * (float)b->progress / (float)BK[b->kind].build;
        arc_mesh_style st = { .tint = TEAM_RGB[b->team], .recolour = 0.85f, .whiten = b->flash > 0 ? 0.5f : 0, .charred = b->hp < BK[b->kind].hp / 4 ? 0.4f : 0,
                              .outline = G.selb == k ? 0.06f : 0, .outline_rgb = 0xFFFFFF };
        arc_draw_mesh_styled(m_bld[b->kind], arc_m4_trs_y(bcentre(b), b->team == GREEN ? 3.14159265f * 0.75f : -3.14159265f * 0.25f, arc_v3_make(1, f, 1)), &st);
        if (G.selb == k) arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_TILE, .x = bcentre(b).x, .z = bcentre(b).z, .size = (float)BK[b->kind].size + 0.6f, .inner = 0.15f,
                                                         .edge_rgb = 0xFFFFFF, .edge_width = 2, .fill_rgb = 0xFFFFFF, .fill_alpha = 0.08f });
        if (G.selb == k && b->has_rally) arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_ARROW, .x = bcentre(b).x, .z = bcentre(b).z, .x2 = b->rally.x, .z2 = b->rally.z,
                                                                          .fill_rgb = 0xFFFFFF, .fill_alpha = 0.3f, .dash = 0.6f, .edge_rgb = 0xFFFFFF, .edge_width = 1 });
    }
    /* units */
    arc_mesh_style base = { .outline = 0.025f, .outline_rgb = 0x202018, .recolour = 1.0f };
    for (int i = 0; i < G.nu; i++) {
        if (!G.u[i].on) continue;
        uint32_t tint = TEAM_RGB[G.u[i].team];
        if (G.sel[i]) arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = G.cu[i].pos.x, .z = G.cu[i].pos.z, .size = G.cu[i].radius * 2.6f, .inner = 0.78f,
                                                     .fill_rgb = 0x80FF80, .fill_alpha = 0.9f });
        if (G.u[i].kind == K_TANK) draw_tank(i, tint, &base); else draw_soldier(i, tint, &base);
    }
    /* shots: tracers, shells on their arc */
    for (int t = 0; t < MAXTRACE; t++) if (G.tr[t].t > 0) arc_draw_line(G.tr[t].a, G.tr[t].b, 0xFFE8A0);
    for (int s = 0; s < MAXSHELL; s++) if (G.sh[s].on) {
        const Shell *h = &G.sh[s]; float f = (float)h->t / (float)h->dur;
        arc_v3 p = arc_v3_add(h->from, arc_v3_scale(arc_v3_sub(h->to, h->from), f)); p.y += 4.0f * f * (1.0f - f) * (1.0f + dist2d(h->from, h->to) * 0.15f);
        arc_draw_mesh_styled(m_ball, arc_m4_trs_y(p, 0, arc_v3_make(0.3f, 0.3f, 0.3f)), &(arc_mesh_style){ .tint = 0x303030, .emissive = 0.2f });
    }
    if (G.ping_t > 0) arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = G.ping.x, .z = G.ping.z, .size = 0.6f + (float)(40 - (G.ping_t % 40)) * 0.04f,
                                                     .fill_rgb = G.ping_rgb, .fill_alpha = (float)G.ping_t / 40.0f, .on_top = true });
    /* the building being placed */
    if (G.placing >= 0) {
        int x, z; place_cell(G.place_at, G.placing, &x, &z);
        float s = (float)BK[G.placing].size; bool ok = can_place(G.placing, x, z) && G.bricks[GREEN] >= BK[G.placing].cost;
        arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_TILE, .x = (float)x + s * 0.5f, .z = (float)z + s * 0.5f, .size = s, .fill_rgb = ok ? 0x40FF60 : 0xFF4040,
                                       .fill_alpha = 0.35f, .edge_rgb = ok ? 0x40FF60 : 0xFF4040, .edge_width = 2, .on_top = true });
        arc_draw_mesh_styled(m_bld[G.placing], arc_m4_trs_y(arc_v3_make((float)x + s * 0.5f, 0, (float)z + s * 0.5f), 3.14159265f * 0.75f, arc_v3_make(1, 1, 1)),
                             &(arc_mesh_style){ .tint = ok ? 0xA0FFA0 : 0xFF8080, .transparency = 0.5f });
    }
    arc_draw_particles();
    /* bars: damaged or selected units, damaged buildings */
    arc_bar *bars = (arc_bar *)arc_arena_alloc(arc_frame(), sizeof(arc_bar) * (MAXU + MAXB), 4); int nb = 0;
    if (bars) {
        for (int i = 0; i < G.nu; i++) if (unit_alive(i) && (G.sel[i] || G.u[i].hp < UK[G.u[i].kind].hp)) {
            float f = (float)G.u[i].hp / (float)UK[G.u[i].kind].hp;
            bars[nb++] = (arc_bar){ G.cu[i].pos, f, f > 0.6f ? 0x50E050u : f > 0.3f ? 0xE8C040u : 0xE04040u };
        }
        arc_draw_bars(bars, nb, 22, 3, 1.9f);
        nb = 0;
        for (int k = 0; k < MAXB; k++) if (G.b[k].on && (G.b[k].hp < BK[G.b[k].kind].hp || G.selb == k)) {
            float f = (float)G.b[k].hp / (float)BK[G.b[k].kind].hp;
            bars[nb++] = (arc_bar){ bcentre(&G.b[k]), f, bdone(&G.b[k]) ? (f > 0.6f ? 0x50E050u : f > 0.3f ? 0xE8C040u : 0xE04040u) : 0x60A0FFu };
        }
        arc_draw_bars(bars, nb, 70, 6, BK[B_HQ].height + 0.8f);
    }
    /* the drag box, the HUD, the minimap */
    if (G.drag) arc_draw_select_box(G.drag_from, arc_mouse(), 0x80FF80);
    int pop = team_pop(GREEN), sec = G.tick / 60;
    arc_draw_rect(0, 0, (float)arc_width(), 34, 0xA0201810);
    arc_draw_textf(14, 9, 2, 0xFFE070, "BRICKS %d", G.bricks[GREEN]);
    arc_draw_textf(210, 9, 2, 0xE0E8D0, "ARMY %d/%d", pop, POP_CAP);
    arc_draw_textf(400, 9, 2, 0xC8C0B0, "%d:%02d", sec / 60, sec % 60);
    arc_draw_textf((float)arc_width() - 360, 9, 2, 0xC8C0B0, "ENEMY WAVE %d", G.ai.wave);
    if (G.msg_t > 0) arc_draw_text((float)arc_width() * 0.5f - (float)strlen(G.msg) * 8.0f, 60, 2, 0xFFFFFF, G.msg);
    if (G.placing >= 0) arc_draw_text((float)arc_width() * 0.5f - 280, 90, 2, 0xC0FFC0, "Left-click to place, right-click to cancel");
    if (G.phase != PH_PLAY) {
        const char *t = G.phase == PH_WON ? "VICTORY" : "DEFEAT";
        float sc = 6.0f + (G.banner < 30 ? (30.0f - (float)G.banner) * 0.1f : 0);
        arc_draw_text((float)arc_width() * 0.5f - (float)strlen(t) * 4.0f * sc, (float)arc_height() * 0.3f, sc, G.phase == PH_WON ? 0xFFE060 : 0xFF6050, t);
    }
    arc_v3 *dots = (arc_v3 *)arc_arena_alloc(arc_frame(), sizeof(arc_v3) * (MAXU + MAXB * 9 + MAXPILE), 4);
    uint32_t *dc = (uint32_t *)arc_arena_alloc(arc_frame(), sizeof(uint32_t) * (MAXU + MAXB * 9 + MAXPILE), 4);
    if (dots && dc) {
        int nd = 0;
        for (int p = 0; p < MAXPILE; p++) if (G.pile[p].bricks > 0) { dots[nd] = pile_pos(p); dc[nd++] = 0xFFD040; }
        for (int k = 0; k < MAXB; k++) if (G.b[k].on) for (int q = 0; q < 9; q++) { arc_v3 c = bcentre(&G.b[k]); dots[nd] = arc_v3_make(c.x + (float)(q % 3 - 1) * 1.6f, 0, c.z + (float)(q / 3 - 1) * 1.6f); dc[nd++] = G.b[k].team == GREEN ? 0x60D060 : 0xE0C890; }
        for (int i = 0; i < G.nu; i++) if (unit_alive(i)) { dots[nd] = G.cu[i].pos; dc[nd++] = G.u[i].team == GREEN ? 0x90FF70 : 0xFFE0A0; }
        float mx, my, mw, mh; minimap_rect(&mx, &my, &mw, &mh);
        arc_minimap m = minimap(dots, dc, nd);
        arc_draw_minimap(&m, mx, my, mw, mh);
    }
}

/* ---- tests and agents ---- */
static void dump(arc_json *j) {
    static const char *PH[3] = { "play", "won", "lost" };
    arc_json_str_k(j, "phase", PH[G.phase]);
    arc_json_num_k(j, "time", (double)G.tick / 60.0);
    arc_json_arr_k(j, "bricks"); arc_json_int(j, G.bricks[0]); arc_json_int(j, G.bricks[1]); arc_json_end(j);
    arc_json_arr_k(j, "deposited"); arc_json_int(j, G.deposited[0]); arc_json_int(j, G.deposited[1]); arc_json_end(j);
    arc_json_arr_k(j, "kills"); arc_json_int(j, G.kills[0]); arc_json_int(j, G.kills[1]); arc_json_end(j);
    for (int t = 0; t < 2; t++) {
        int cnt[NUK] = { 0 }, total = 0, moving = 0, gathering = 0, building = 0, attacking = 0;
        for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == t) {
            cnt[G.u[i].kind]++; total++; moving += G.u[i].order == O_MOVE || G.u[i].order == O_AMOVE;
            gathering += G.u[i].order == O_GATHER; building += G.u[i].order == O_BUILD; attacking += G.u[i].order == O_ATTACK;
        }
        arc_json_obj_k(j, TEAM_NAME[t]);
        arc_json_int_k(j, "units", total);
        for (int k = 0; k < NUK; k++) arc_json_int_k(j, UK[k].name, cnt[k]);
        arc_json_int_k(j, "moving", moving); arc_json_int_k(j, "gathering", gathering); arc_json_int_k(j, "building", building); arc_json_int_k(j, "attacking", attacking);
        for (int k = 0; k < NBK; k++) arc_json_int_k(j, BK[k].name, count_b(t, k, true));
        int h = find_hq(t); arc_json_int_k(j, "hq_hp", h >= 0 ? G.b[h].hp : 0);
        arc_json_end(j);
    }
    arc_json_arr_k(j, "buildings");
    for (int k = 0; k < MAXB; k++) if (G.b[k].on) {
        const Building *b = &G.b[k];
        arc_json_obj(j); arc_json_int_k(j, "id", k); arc_json_str_k(j, "kind", BK[b->kind].name); arc_json_str_k(j, "team", TEAM_NAME[b->team]);
        arc_json_int_k(j, "hp", b->hp); arc_json_bool_k(j, "done", bdone(b)); arc_json_num_k(j, "progress", (double)b->progress / (double)(BK[b->kind].build ? BK[b->kind].build : 1));
        arc_json_int_k(j, "queue", b->nq); arc_json_int_k(j, "x", b->x); arc_json_int_k(j, "z", b->z); arc_json_end(j);
    }
    arc_json_end(j);
    arc_json_arr_k(j, "piles"); for (int p = 0; p < MAXPILE; p++) arc_json_int(j, G.pile[p].bricks); arc_json_end(j);
    int ids[MAXU]; arc_json_int_k(j, "selected", selected(ids)); arc_json_int_k(j, "selected_building", G.selb);
    arc_json_int_k(j, "placing", G.placing);
    arc_json_obj_k(j, "ai"); arc_json_bool_k(j, "on", *AI_ON >= 0.5f); arc_json_int_k(j, "wave", G.ai.wave); arc_json_int_k(j, "wave_size", G.ai.wave_size); arc_json_int_k(j, "first_wave", G.ai.first_wave); arc_json_end(j);
    arc_json_obj_k(j, "cam"); arc_json_num_k(j, "x", G.rig.target_now.x); arc_json_num_k(j, "z", G.rig.target_now.z); arc_json_num_k(j, "zoom", G.rig.zoom_now); arc_json_end(j);
    arc_json_int_k(j, "fields_built", (long long)arc_flow_get_stats(F).builds);
    int inside = 0; for (int i = 0; i < G.nu; i++) if (unit_alive(i)) inside += arc_flow_blocked_at(F, G.cu[i].pos);
    arc_json_int_k(j, "units_inside_blocked", inside);
    static const char *ON[6] = { "idle", "move", "amove", "attack", "gather", "build" };
    arc_json_arr_k(j, "units");
    for (int i = 0; i < G.nu; i++) if (unit_alive(i)) {
        arc_json_obj(j); arc_json_int_k(j, "id", i); arc_json_str_k(j, "kind", UK[G.u[i].kind].name); arc_json_str_k(j, "team", TEAM_NAME[G.u[i].team]);
        arc_json_num_k(j, "x", G.cu[i].pos.x); arc_json_num_k(j, "z", G.cu[i].pos.z); arc_json_int_k(j, "hp", G.u[i].hp);
        arc_json_str_k(j, "order", ON[G.u[i].order]); arc_json_int_k(j, "carry", G.u[i].carry); arc_json_end(j);
    }
    arc_json_end(j);
}
static int kind_of(const char *s) { for (int k = 0; k < NUK; k++) if (!strcmp(s, UK[k].name)) return k; return -1; }
static int bkind_of(const char *s) { for (int k = 0; k < NBK; k++) if (!strcmp(s, BK[k].name)) return k; return -1; }
static int team_of(const char *s) { return !strcmp(s, "tan") || !strcmp(s, "1") ? TAN : GREEN; }
static bool command(const char *name, int argc, const char **argv) {
    int ids[MAXU], n = selected(ids);
    if (!strcmp(name, "select") && argc >= 1) {
        memset(G.sel, 0, sizeof G.sel); G.selb = -1;
        if (!strcmp(argv[0], "all")) { for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == GREEN) G.sel[i] = 1; }
        else if (!strcmp(argv[0], "army")) { for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == GREEN && G.u[i].kind != K_WORKER) G.sel[i] = 1; }
        else if (!strcmp(argv[0], "kind") && argc >= 2) { int k = kind_of(argv[1]); for (int i = 0; i < G.nu; i++) if (unit_alive(i) && G.u[i].team == GREEN && G.u[i].kind == k) G.sel[i] = 1; }
        else if (!strcmp(argv[0], "id") && argc >= 2) { int i = atoi(argv[1]); if (unit_alive(i)) G.sel[i] = 1; }
        else if (!strcmp(argv[0], "building") && argc >= 2) { int k = bkind_of(argv[1]); for (int b = 0; b < MAXB; b++) if (G.b[b].on && G.b[b].team == GREEN && G.b[b].kind == k) { G.selb = b; break; } }
        return true;
    }
    if ((!strcmp(name, "move") || !strcmp(name, "amove")) && argc >= 2) { order_move(ids, n, arc_v3_make((float)atof(argv[0]), 0, (float)atof(argv[1])), name[0] == 'a'); return true; }
    if (!strcmp(name, "attack_unit") && argc >= 1) { int t = atoi(argv[0]); if (unit_alive(t)) order_attack(ids, n, t, -1); return true; }
    if (!strcmp(name, "attack_building") && argc >= 1) { int b = atoi(argv[0]); if (b >= 0 && b < MAXB && G.b[b].on) order_attack(ids, n, -1, b); return true; }
    if (!strcmp(name, "gather")) { order_gather(ids, n, argc >= 1 ? atoi(argv[0]) : -1); return true; }
    if (!strcmp(name, "stop")) { for (int q = 0; q < n; q++) { G.u[ids[q]].order = O_IDLE; stop_unit(ids[q]); } return true; }
    if (!strcmp(name, "train") && argc >= 1) { int k = kind_of(argv[0]), c = argc >= 2 ? atoi(argv[1]) : 1; int t = argc >= 3 ? team_of(argv[2]) : GREEN; for (int q = 0; q < c && k >= 0; q++) train(t, k); return true; }
    if (!strcmp(name, "build") && argc >= 3) { int k = bkind_of(argv[0]); int t = argc >= 4 ? team_of(argv[3]) : GREEN; if (k >= 0) place_building(t, k, atoi(argv[1]), atoi(argv[2]), t == GREEN ? ids : NULL, t == GREEN ? n : 0); return true; }
    if (!strcmp(name, "bricks") && argc >= 1) { G.bricks[argc >= 2 ? team_of(argv[1]) : GREEN] = atoi(argv[0]); return true; }
    if (!strcmp(name, "spawn") && argc >= 4) {
        int k = kind_of(argv[0]), c = atoi(argv[1]), t = argc >= 5 ? team_of(argv[4]) : GREEN; float x = (float)atof(argv[2]), z = (float)atof(argv[3]);
        for (int q = 0; q < c && k >= 0; q++) { float a = (float)q * 2.4f, r = 0.9f * arc_sqrtf((float)q); spawn_unit(t, k, arc_v3_make(x + arc_cosf(a) * r, 0, z + arc_sinf(a) * r)); }
        return true;
    }
    if (!strcmp(name, "ai") && argc >= 1) { *AI_ON = !strcmp(argv[0], "on") ? 1.0f : 0.0f; return true; }
    if (!strcmp(name, "ai_wave")) { G.ai.wave_size = 1; G.ai.next_think = 0; G.ai.first_wave = 0; return true; }
    if (!strcmp(name, "kill_hq") && argc >= 1) { int h = find_hq(team_of(argv[0])); if (h >= 0) hurt_building(h, 100000, 1 - team_of(argv[0])); return true; }
    if (!strcmp(name, "look_at") && argc >= 2) { look_at((float)atof(argv[0]), (float)atof(argv[1])); arc_cam_rig_snap(&G.rig); return true; }
    if (!strcmp(name, "minimap_click") && argc >= 2) {
        float x, y, w, h; minimap_rect(&x, &y, &w, &h); arc_v3 p;
        if (minimap_at(arc_v2_make(x + (float)atof(argv[0]) * w, y + (float)atof(argv[1]) * h), &p)) look_at(p.x, p.z);
        return true;
    }
    if (!strcmp(name, "restart")) { new_game(); return true; }
    return false;
}
/* the game struct, then the flow grid (costs, buildings' blocks and the field cache's bookkeeping) */
static size_t save_state(void *buf, size_t cap) {
    size_t fs = arc_flow_save(F, NULL, 0), need = sizeof G + fs;
    if (cap >= need) { memcpy(buf, &G, sizeof G); arc_flow_save(F, (uint8_t *)buf + sizeof G, fs); }
    return need;
}
static bool load_state(const void *buf, size_t size) {
    if (size < sizeof G) return false;
    memcpy(&G, buf, sizeof G);
    return arc_flow_load(F, (const uint8_t *)buf + sizeof G, size - sizeof G);
}

arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "{title}", .width = 1280, .height = 720, .clear_color = 0x4A3424, .init = init, .tick = tick, .draw = draw,
                      .dump = dump, .command = command, .save_state = save_state, .load_state = load_state, .physical_keys = true, .msaa = 4 };
}
