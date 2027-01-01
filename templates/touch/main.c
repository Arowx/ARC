/* {title} - nine holes of pocket golf for one thumb: Pocket Putt (ARC template "touch").
 *
 * Made for a phone held upright (build.bat android touch), and the same with a mouse. Pull back anywhere and let go: the
 * further, the harder; the dots show the way the ball will take. Pull back to where you began to change your mind. Two
 * fingers turn and zoom the view (right button and wheel with a mouse). The phone's back button (ESC) goes back.
 *
 * What makes it a touch game, to keep when you build your own:
 *   fingers()        every finger through arc_touch_get, the mouse as one more; buttons first, then the game.
 *   buttons()        one list of big buttons, used by tick (taps) and draw. Sizes come from U, a ninth of the screen's width
 *                    (about 7 mm on a phone), places from arc_safe_area(), so notch and rounded corners never cover one.
 *   aim anywhere     the pull starts where the finger is, not on the ball: the thumb never hides what it aims at.
 *   G.aim / G.two    a second finger drops the shot and turns the view; nothing happens until both are off again.
 *   buzz()           a short shake for a putt, a wall, the cup. arc_pad_rumble(0, ...) is the phone's own motor.
 *   Saved            best scores and the sound setting, written the moment they change: a phone may close a game any time.
 * The rest:
 *   COURSE           the holes as strings, far end first: '.' grass, '#' wall, ',' sand, '^ v < >' slopes, 'o' bumper, 'm' moving
 *                    wall, 'J' jump pad, 'T' tee, 'H' hole, '~' or nothing: sea.
 *   step_ball()      the ball's rules, on a Ball and nothing else, so the dots are the same rules run ahead.
 *   Game G           pointer-free: save_state / load_state copy it.
 *   draw             the island is one mesh built from the strings (build_hole); everything else is made here too, no models.
 *   command()        agent commands: hole N, putt DEGREES POWER (0 = away from you, clockwise; power 0..1), tp X Z, view DEGREES ZOOM.
 *   arc_var          tunables: power, friction.
 * Grow it: more holes (add to COURSE), a second player taking turns, a ball to unlock, coins on the way.
 */
#include "arc.h"
#include <string.h>
#include <stdlib.h>

#define HOLES 9
#define MW 11
#define MH 17
typedef struct { const char *name; int par; const char *row[MH]; } Hole;
static const Hole COURSE[HOLES] = {
    { "FIRST PUTT", 2, { "", "", "   #####", "  ##...##", "  #..H..#", "  #.....#", "  ##...##", "   #...#", "   #...#", "   #...#", "  ##...##", "  #.....#", "  #..T..#", "  ##...##", "   #####" } },
    { "ROUND THE CORNER", 2, { "", "", "##########", "#........##", "#.H.......#", "#.........#", "#######...#", "      #...#", "      #...#", "      #...#", "      #...#", "      #...#", "      #.T.#", "      #...#", "      #####" } },
    { "THE BEACH", 3, { "", "  #######", "  #..H..#", "  #.....#", "  #,,,..#", "  #,,,,.#", "  #.,,,,#", "  #..,,,#", "  #.....#", "  ###...#", "    #...#", "  ###...#", "  #.....#", "  #.T...#", "  #.....#", "  #######" } },
    { "STEPPING OVER", 3, { "", "  #######", "  #.....#", "  #..H..#", "  #.....#", "  #.....#", "   .....", "    ...", "    ...", "    ...", "   .....", "  #.....#", "  #.....#", "  #..T..#", "  #.....#", "  #######" } },
    { "BUMPER GARDEN", 3, { " #########", " #...H...#", " #.......#", " #.o...o.#", " #.......#", " #...o...#", " #.......#", " #.o...o.#", " #.......#", " #...o...#", " #.......#", " #.......#", " #...T...#", " #.......#", " #########" } },
    { "UPHILL", 3, { " #########", " #.......#", " #.H.....#", " #.......#", " ####vvv##", "    #vvv#", "    #vvv#", "    #...#", " ####...#", " #......#", " #......#", " #...####", " #...#", " #.T.#", " #...#", " #####" } },
    { "MIND THE GATES", 3, { "  #######", "  #..H..#", "  #.....#", "  #.....#", "  #..m..#", "  #.....#", "  #.....#", "  #..m..#", "  #.....#", "  #.....#", "  #.....#", "  #..T..#", "  #.....#", "  #######" } },
    { "LEAP OF FAITH", 2, { "  #######", "  #.....#", "  #..H..#", "  #.....#", "  #.....#", "   .....", "", "", "    ...", "   #JJJ#", "   #...#", "   #...#", "   #...#", "   #...#", "   #.T.#", "   #...#", "   #####" } },
    { "THE WHOLE WORLD", 5, { "###########", "#..>>>>...#", "#..>>>>...#", "#..####...#", "#..#  #.o.#", "#..#  #...#", "#..#  #,,,#", "#..#  #,,,#", "#..#  #...#", "#m.#  ##.##", "#..#   ...", "#..##  ...", "#...# ##.##", "#.T.# #...#", "#...# #.H.#", "##### #...#", "      #####" } },
};
enum { TITLE, PICK, AIM, ROLL, SPLASH, SUNK, CARD };
enum { EV_WALL = 1, EV_BUMP = 2, EV_JUMP = 4, EV_LAND = 8, EV_SUNK = 16, EV_FALL = 32 };
#define BR 0.19f      /* the ball's radius */
#define CUP 0.34f
#define SEA -0.62f
#define MAX_MOVERS 4
#define MAX_BUMPERS 8

typedef struct { float x, y, z, vx, vy, vz; float hit; int bumper; } Ball;   /* y: above the grass; hit: how hard the last wall was */
typedef struct {
    int phase, t, hole, strokes, score[HOLES];      /* t: ticks in this phase; score: this round (0 = not played) */
    Ball b; float was[3], rest[2];                  /* was: the tick before, for drawing between ticks; rest: where the last shot began */
    int clock;                                      /* moves the gates */
    bool aim, two; float from[2], pull[2];          /* a shot being pulled: where the finger went down, how far it is now (in U) */
    float yaw, zoom, look[2], grip[3];              /* the view; grip: the two fingers' angle, distance and the zoom when they met */
    int held; bool is_best;                         /* the button under the finger + 1 */
    float bump[MAX_BUMPERS], flash;
} Game;
static Game G;
typedef struct { int version, best[HOLES]; bool quiet; } Saved;
static Saved S;
typedef struct { int id; float x, y, w, h; const char *text; bool main; } Btn;
enum { B_PLAY = 1, B_PICK, B_SOUND, B_AGAIN, B_NEXT, B_BACK, B_HOLE };   /* B_HOLE + n */

static float v_power, v_friction, *POWER, *FRICTION, U = 60;
static arc_font font; static arc_sound s_putt, s_wall, s_bump, s_jump, s_cup, s_splash, s_tap, s_win; static arc_music music;
static arc_mesh m_island, m_ball, m_dot, m_cup, m_ring, m_pole, m_flag, m_bumper, m_gate, m_islet, m_palm, m_arrow; static int built = -1;
static arc_v2 bumper[MAX_BUMPERS], mover[MAX_MOVERS], tee, cup, mid, half; static int nbumper, nmover, known = -1;
static const arc_fx FX_TRAIL = { .life = 0.4f, .speed = 0.1f, .spread = 3, .size = 0.16f, .size_end = 0.02f, .color = 0xFFFFFF, .alpha = 0.5f, .burst = 1 };
static const arc_fx FX_PUFF = { .life = 0.4f, .speed = 1.6f, .spread = 1.4f, .size = 0.14f, .size_end = 0.3f, .color = 0xFFF8E0, .alpha = 0.7f, .drag = 3, .burst = 7 };
static const arc_fx FX_DROPS = { .life = 0.9f, .speed = 5, .speed_var = 2, .spread = 0.6f, .size = 0.2f, .size_end = 0.05f, .color = 0xE8FAFF, .gravity = { 0, -12, 0 }, .burst = 26 };
static const arc_fx FX_CONFETTI = { .life = 2.2f, .life_var = 0.6f, .speed = 7, .speed_var = 3, .spread = 0.6f, .size = 0.16f, .color = 0xFF5A78, .color_end = 0x40C8FF, .gravity = { 0, -6, 0 }, .drag = 0.9f, .spin = 6, .spin_var = 6, .burst = 90 };

/* ---- the course ---- */
static char cell(int hole, int cx, int cz) {
    if (cx < 0 || cx >= MW || cz < 0 || cz >= MH || !COURSE[hole].row[cz]) return ' ';
    const char *r = COURSE[hole].row[cz]; return cx < (int)strlen(r) ? r[cx] : ' ';
}
static bool sea_at(char c) { return c == ' ' || c == '~'; }
static char under(int hole, float x, float z) { return cell(hole, (int)floorf(x), (int)floorf(z)); }
static void find_things(int hole) {   /* what stands on a hole: worked out from the strings, not saved */
    if (known == hole) return;
    known = hole; nbumper = nmover = 0; float x0 = MW, x1 = 0, z0 = MH, z1 = 0;
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) {
        arc_v2 p = arc_v2_make((float)x + 0.5f, (float)z + 0.5f); char c = cell(hole, x, z);
        if (!sea_at(c)) { x0 = arc_minf(x0, p.x); x1 = arc_maxf(x1, p.x); z0 = arc_minf(z0, p.y); z1 = arc_maxf(z1, p.y); }
        if (c == 'T') tee = p;
        if (c == 'H') cup = p;
        if (c == 'o' && nbumper < MAX_BUMPERS) bumper[nbumper++] = p;
        if (c == 'm' && nmover < MAX_MOVERS) mover[nmover++] = p;
    }
    mid = arc_v2_make((x0 + x1) / 2, (z0 + z1) / 2); half = arc_v2_make((x1 - x0) / 2 + 0.5f, (z1 - z0) / 2 + 0.5f);   /* how big it is, for the camera */
}
static float gate_x(int i, int clock, float *speed) {   /* gates slide from side to side, every other one the other way */
    float a = (float)clock * 0.03f + (i & 1 ? 3.14159f : 0), reach = known == HOLES - 1 ? 0.45f : 1.5f;
    if (speed) *speed = cosf(a) * reach * 0.03f * 60;
    return mover[i].x + sinf(a) * reach;
}
/* push the ball out of a box and turn it back; the box itself moves at mvx */
static int hit_box(Ball *b, float x0, float z0, float x1, float z1, float mvx) {
    float px = arc_clampf(b->x, x0, x1), pz = arc_clampf(b->z, z0, z1), dx = b->x - px, dz = b->z - pz, d2 = dx * dx + dz * dz;
    if (d2 >= BR * BR) return 0;
    if (d2 < 1e-8f) { dx = b->x - (x0 + x1) / 2; dz = b->z - (z0 + z1) / 2; if (fabsf(dx) * (z1 - z0) > fabsf(dz) * (x1 - x0)) { px = dx > 0 ? x1 : x0; dx = dx > 0 ? 1.0f : -1.0f; dz = 0; } else { pz = dz > 0 ? z1 : z0; dz = dz > 0 ? 1.0f : -1.0f; dx = 0; } d2 = 1; }
    float d = sqrtf(d2); dx /= d; dz /= d; b->x = px + dx * (BR + 0.001f); b->z = pz + dz * (BR + 0.001f);
    float vn = (b->vx - mvx) * dx + b->vz * dz; if (vn >= 0) return 0;
    b->vx -= 1.78f * vn * dx; b->vz -= 1.78f * vn * dz; b->hit = -vn; return EV_WALL;
}
/* one tick of the ball, and what happened. Only *b changes: the dots run it ahead on a copy */
static int step_ball(Ball *b, int hole, int clock) {
    int ev = 0; find_things(hole);
    for (int sub = 0; sub < 4; sub++) {
        float dt = arc_dt() / 4; b->x += b->vx * dt; b->z += b->vz * dt;
        char c = under(hole, b->x, b->z); bool air = b->y > 0 || b->vy > 0;
        if (air) { b->vy -= 16 * dt; b->y += b->vy * dt; if (b->y <= 0 && !sea_at(c)) { b->y = 0; if (b->vy < -3) { b->vy *= -0.3f; ev |= EV_LAND; } else b->vy = 0; air = false; } }
        if (!air || b->y <= 0) {
            if (sea_at(c)) return ev | EV_FALL;
            float sp = sqrtf(b->vx * b->vx + b->vz * b->vz), slow = c == ',' ? 11.0f : *FRICTION;
            if (c == '^') b->vz -= 7 * dt;
            else if (c == 'v') b->vz += 7 * dt;
            else if (c == '<') b->vx -= 7 * dt;
            else if (c == '>') b->vx += 7 * dt;
            if (sp > 0) { float k = arc_maxf(0, 1 - (slow + 0.35f * sp) * dt / sp); b->vx *= k; b->vz *= k; }
            if (c == 'J' && sp > 3 && b->vy <= 0) { b->vy = 5.2f; ev |= EV_JUMP; }
            float hx = cup.x - b->x, hz = cup.y - b->z, hd = sqrtf(hx * hx + hz * hz);
            if (hd < CUP && sp < 8.5f) { if (hd < CUP * 0.75f) return ev | EV_SUNK; b->vx += hx / hd * 14 * dt; b->vz += hz / hd * 14 * dt; }   /* the lip pulls it in, unless it is too fast */
        }
        if (b->y < 0.45f) {
            int cx = (int)floorf(b->x), cz = (int)floorf(b->z);
            for (int z = cz - 1; z <= cz + 1; z++) for (int x = cx - 1; x <= cx + 1; x++) if (cell(hole, x, z) == '#') ev |= hit_box(b, (float)x, (float)z, (float)x + 1, (float)z + 1, 0);
            for (int i = 0; i < nmover; i++) { float mv, mx = gate_x(i, clock, &mv); ev |= hit_box(b, mx - 0.75f, mover[i].y - 0.16f, mx + 0.75f, mover[i].y + 0.16f, mv); }
            for (int i = 0; i < nbumper; i++) {
                float dx = b->x - bumper[i].x, dz = b->z - bumper[i].y, d = sqrtf(dx * dx + dz * dz), r = 0.42f + BR; if (d >= r || d < 1e-4f) continue;
                dx /= d; dz /= d; float vn = b->vx * dx + b->vz * dz, out = arc_maxf(5, -vn); b->x = bumper[i].x + dx * r; b->z = bumper[i].y + dz * r;
                b->vx += (out - vn) * dx; b->vz += (out - vn) * dz; b->hit = out; b->bumper = i; ev |= EV_BUMP;
            }
        }
    }
    return ev;
}
static float speed_of(const Ball *b) { return sqrtf(b->vx * b->vx + b->vz * b->vz); }

/* ---- the game ---- */
static void go(int phase) { G.phase = phase; G.t = 0; G.held = 0; G.aim = false; }
static void store(void) { S.version = 1; arc_save("pocket_putt", &S, sizeof S); }
static void sound(arc_sound s, float volume, float pitch) { if (!S.quiet) arc_play_ex(s, volume, 0, pitch, false); }
static void buzz(float strong, float seconds) { arc_pad_rumble(0, strong, strong, seconds); }
static void set_music(void) { arc_music_set_volume(music, S.quiet ? 0 : 0.3f); }
static void rest_at(float x, float z) { memset(&G.b, 0, sizeof G.b); G.b.x = G.was[0] = G.rest[0] = x; G.b.z = G.was[2] = G.rest[1] = z; G.was[1] = 0; }
static void start_hole(int hole) {
    G.hole = arc_clampi(hole, 0, HOLES - 1); find_things(G.hole); G.strokes = 0; G.yaw = 0; G.zoom = 1; G.is_best = false; memset(G.bump, 0, sizeof G.bump);
    rest_at(tee.x, tee.y); G.look[0] = mid.x; G.look[1] = mid.y; go(AIM);
}
static int open_holes(void) { int n = 1; while (n < HOLES && S.best[n - 1]) n++; return n; }   /* a hole opens when the one before is done */
static int round_total(int *par) { int n = 0; *par = 0; for (int i = 0; i < HOLES; i++) if (G.score[i]) { n += G.score[i]; *par += COURSE[i].par; } return n; }
static int stars_for(int hole, int strokes) { return !strokes ? 0 : strokes < COURSE[hole].par || strokes == 1 ? 3 : strokes == COURSE[hole].par ? 2 : 1; }
static const char *word_for(int strokes, int par) {
    static const char *const W[] = { "ALBATROSS!", "EAGLE!", "BIRDIE!", "PAR", "BOGEY", "DOUBLE BOGEY" };
    return strokes == 1 ? "HOLE IN ONE!" : W[arc_clampi(strokes - par + 3, 0, 5)];
}
static void putt(float dx, float dz, float power) {
    power = arc_clampf(power, 0, 1); float v = 1.2f + powf(power, 1.25f) * *POWER;
    G.rest[0] = G.b.x; G.rest[1] = G.b.z; G.b.vx = dx * v; G.b.vz = dz * v; G.b.y = G.b.vy = 0; G.strokes++; go(ROLL);
    sound(s_putt, 0.35f + 0.5f * power, 0.9f + 0.3f * power); buzz(0.3f + 0.5f * power, 0.05f);
}
/* the pull in the world: back towards you = away from you. false: too short, no shot */
static bool shot(float *dx, float *dz, float *power) {
    float len = sqrtf(G.pull[0] * G.pull[0] + G.pull[1] * G.pull[1]); if (!G.aim || len < 0.5f) return false;
    float r = -G.pull[0] / len, f = G.pull[1] / len, c = cosf(G.yaw), s = sinf(G.yaw);   /* right and forward on the screen */
    *dx = r * c - f * s; *dz = -r * s - f * c; *power = arc_clampf((len - 0.5f) / 3.3f, 0, 1); return true;
}
static int buttons(Btn *out) {
    arc_rectf a = arc_safe_area(); U = arc_minf(a.w / 9, a.h / 16); float cx = a.x + a.w / 2, bottom = a.y + a.h, m = U * 0.35f; int n = 0;
#define B(i, bx, by, bw, bh, t, big) out[n++] = (Btn){ i, bx, by, bw, bh, t, big }
    if (G.phase == TITLE) {
        B(B_PLAY, cx - 2.6f * U, bottom - 4.9f * U, 5.2f * U, 1.7f * U, "PLAY", true); B(B_PICK, cx - 2.6f * U, bottom - 2.9f * U, 5.2f * U, 1.3f * U, "HOLES", false);
        B(B_SOUND, a.x + a.w - 2.6f * U - m, a.y + m, 2.6f * U, 1.1f * U, S.quiet ? "SOUND OFF" : "SOUND ON", false);
    } else if (G.phase == PICK) {
        for (int i = 0; i < HOLES; i++) B(B_HOLE + i, cx - 3.9f * U + (float)(i % 3) * 2.7f * U, a.y + a.h / 2 - 4.2f * U + (float)(i / 3) * 2.9f * U, 2.4f * U, 2.6f * U, "", false);
        B(B_BACK, cx - 2.0f * U, bottom - 2.2f * U, 4.0f * U, 1.3f * U, "BACK", false);
    } else if (G.phase == SUNK && G.t > 50) {
        B(B_NEXT, cx - 2.6f * U, bottom - 4.2f * U, 5.2f * U, 1.7f * U, G.hole == HOLES - 1 ? "SCORE CARD" : "NEXT HOLE", true); B(B_AGAIN, cx - 2.6f * U, bottom - 2.2f * U, 5.2f * U, 1.3f * U, "AGAIN", false);
    } else if (G.phase == CARD) B(B_BACK, cx - 2.6f * U, bottom - 2.6f * U, 5.2f * U, 1.6f * U, "DONE", true);
    else if (G.phase != SUNK) { B(B_BACK, a.x + m, a.y + m, 2.1f * U, 1.1f * U, "MENU", false); if (G.strokes) B(B_AGAIN, a.x + a.w - m - 2.3f * U, a.y + m, 2.3f * U, 1.1f * U, "AGAIN", false); }
#undef B
    return n;
}
static void back(void) { if (G.phase == TITLE) arc_quit(); else go(TITLE); }
static void press(int id) {
    sound(s_tap, 0.4f, 1); buzz(0.2f, 0.02f);
    if (id == B_PLAY) { memset(G.score, 0, sizeof G.score); start_hole(open_holes() == HOLES && S.best[HOLES - 1] ? 0 : open_holes() - 1); }
    else if (id == B_PICK) go(PICK);
    else if (id == B_SOUND) { S.quiet = !S.quiet; set_music(); store(); }
    else if (id == B_AGAIN) start_hole(G.hole);
    else if (id == B_NEXT) { if (G.hole == HOLES - 1) go(CARD); else start_hole(G.hole + 1); }
    else if (id == B_BACK) back();
    else if (id >= B_HOLE && id - B_HOLE < open_holes()) start_hole(id - B_HOLE);
}
/* fingers and mouse: one finger presses buttons or pulls a shot, two turn the view */
static void fingers(void) {
    Btn b[12]; int nb = buttons(b), n = arc_touch_count(); float x, y; bool down, up;
    if (n >= 2) {
        const arc_touch *p = arc_touch_get(0), *q = arc_touch_get(1); float dx = q->x - p->x, dy = q->y - p->y, a = atan2f(dy, dx), d = arc_maxf(sqrtf(dx * dx + dy * dy), 1);
        G.aim = false; G.held = 0;
        if (!G.two || q->pressed) { G.two = true; G.grip[1] = d; G.grip[2] = G.zoom; }
        else { G.yaw = arc_wrap_angle(G.yaw + arc_wrap_angle(a - G.grip[0])); G.zoom = arc_clampf(G.grip[2] * G.grip[1] / d, 0.55f, 1.5f); }
        G.grip[0] = a; return;
    }
    if (n == 1) { const arc_touch *p = arc_touch_get(0); x = p->x; y = p->y; down = p->pressed; up = p->released; if (G.two) { G.two = !up; return; } }
    else {
        arc_v2 m = arc_mouse(); x = m.x; y = m.y; down = arc_key_pressed(ARC_MOUSE_LEFT); up = arc_key_released(ARC_MOUSE_LEFT); G.two = false;
        if (arc_key_down(ARC_MOUSE_RIGHT)) { G.yaw = arc_wrap_angle(G.yaw - arc_mouse_delta().x * 0.008f); G.aim = false; }
        G.zoom = arc_clampf(G.zoom * (1 - 0.1f * arc_mouse_wheel()), 0.55f, 1.5f);
    }
    int over = 0; for (int i = 0; i < nb; i++) if (x >= b[i].x - 0.1f * U && x < b[i].x + b[i].w + 0.1f * U && y >= b[i].y - 0.1f * U && y < b[i].y + b[i].h + 0.1f * U) over = b[i].id;
    if (down) { G.held = over; if (!over && G.phase == AIM) { G.aim = true; G.from[0] = x; G.from[1] = y; } }
    if (G.aim) { G.pull[0] = (x - G.from[0]) / U; G.pull[1] = (y - G.from[1]) / U; }
    if (up) {
        float dx, dz, power; int h = G.held; G.held = 0;
        if (h && h == over) press(h);
        else if (shot(&dx, &dz, &power)) putt(dx, dz, power);
        G.aim = false;
    }
}
static void tick_roll(void) {
    int ev = step_ball(&G.b, G.hole, G.clock); arc_v3 at = arc_v3_make(G.b.x, G.b.y + BR, G.b.z);
    if (ev & EV_WALL && G.b.hit > 0.6f) { float k = arc_clampf(G.b.hit / 10, 0, 1); sound(s_wall, 0.15f + 0.6f * k, 0.9f + 0.2f * k); buzz(0.15f + 0.4f * k, 0.03f); if (k > 0.25f) arc_fx_burst(&FX_PUFF, at, arc_v3_make(0, 1, 0), 0); }
    if (ev & EV_BUMP) { G.bump[G.b.bumper] = 1; sound(s_bump, 0.5f, 1 + 0.06f * (float)G.b.bumper); buzz(0.6f, 0.05f); arc_fx_burst(&FX_PUFF, at, arc_v3_make(0, 1, 0), 0); }
    if (ev & EV_JUMP) { sound(s_jump, 0.5f, 1); buzz(0.4f, 0.06f); }
    if (ev & EV_LAND) { sound(s_wall, 0.3f, 0.6f); arc_fx_burst(&FX_PUFF, at, arc_v3_make(0, 1, 0), 0); }
    if (G.t % 2 == 0 && speed_of(&G.b) > 2.5f) arc_fx_burst(&FX_TRAIL, at, arc_v3_make(0, 1, 0), 1);
    if (ev & EV_SUNK) {
        G.score[G.hole] = G.strokes; G.is_best = !S.best[G.hole] || G.strokes < S.best[G.hole]; if (G.is_best) { S.best[G.hole] = G.strokes; store(); }
        bool good = G.strokes <= COURSE[G.hole].par; sound(s_cup, 0.7f, 1); if (good) sound(s_win, 0.5f, 1);
        buzz(1, good ? 0.35f : 0.15f); arc_fx_burst(&FX_CONFETTI, arc_v3_make(cup.x, 0.5f, cup.y), arc_v3_make(0, 1, 0), good ? 0 : 20);
        G.b.vx = G.b.vz = 0; G.b.x = cup.x; G.b.z = cup.y; go(SUNK); arc_event("sunk", "\"hole\":%d,\"strokes\":%d", G.hole + 1, G.strokes);
    } else if (ev & EV_FALL) { arc_fx_burst(&FX_DROPS, arc_v3_make(G.b.x, SEA, G.b.z), arc_v3_make(0, 1, 0), 0); sound(s_splash, 0.6f, 1); buzz(0.7f, 0.2f); G.strokes++; go(SPLASH); }
    else if (G.b.y <= 0 && G.b.vy <= 0 && speed_of(&G.b) < 0.12f && !strchr("^v<>", under(G.hole, G.b.x, G.b.z))) { G.b.vx = G.b.vz = 0; go(AIM); }
}
static void tick(void) {
    G.was[0] = G.b.x; G.was[1] = G.b.y; G.was[2] = G.b.z; G.t++; G.clock++; find_things(G.hole);
    for (int i = 0; i < MAX_BUMPERS; i++) G.bump[i] *= 0.88f;
    if (arc_key_pressed(ARC_KEY_ESCAPE)) { back(); return; }
    fingers();
    if (G.phase == ROLL) tick_roll();
    else if (G.phase == AIM) for (int i = 0; i < nmover; i++) { float mv, mx = gate_x(i, G.clock, &mv); hit_box(&G.b, mx - 0.75f, mover[i].y - 0.16f, mx + 0.75f, mover[i].y + 0.16f, mv); G.b.vx = G.b.vz = 0; }   /* a gate pushes a ball that lies in its way */
    else if (G.phase == SPLASH && G.t > 45) { rest_at(G.rest[0], G.rest[1]); go(AIM); }
    else if (G.phase == TITLE) G.yaw = arc_wrap_angle(G.yaw + 0.0025f);
    float k = G.phase == AIM || G.phase == ROLL ? 0.25f + 0.75f * arc_clampf(1.2f - G.zoom, 0, 0.6f) : 0;   /* the whole hole, a little towards the ball; closer up, more so. Slowly, so the dots stand still */
    G.look[0] += (arc_lerpf(mid.x, G.b.x, k * 0.6f) - G.look[0]) * 0.05f; G.look[1] += (arc_lerpf(mid.y + (arc_height() > arc_width() ? -0.7f : 0.4f), G.b.z, k) - G.look[1]) * 0.05f;
}

/* ---- looks ---- */
static float part_of(float a) { return a - floorf(a); }
static uint32_t mix(uint32_t a, uint32_t b, float k) { uint32_t o = 0; for (int s = 0; s < 24; s += 8) o |= (uint32_t)arc_lerpf((float)(a >> s & 255), (float)(b >> s & 255), arc_clampf(k, 0, 1)) << s; return o; }
static arc_v3 v3(float x, float y, float z) { return arc_v3_make(x, y, z); }
static void slab(arc_mesh_builder *b, float x0, float z0, float x1, float z1, float y0, float y1, float e) {   /* a box with its top edges cut */
    arc_v3 l[4] = { v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y0, z0), v3(x0, y0, z0) }, m[4], t[4] = { v3(x0 + e, y1, z1 - e), v3(x1 - e, y1, z1 - e), v3(x1 - e, y1, z0 + e), v3(x0 + e, y1, z0 + e) };
    for (int i = 0; i < 4; i++) { m[i] = l[i]; m[i].y = y1 - e; }
    for (int i = 0; i < 4; i++) { int j = (i + 1) % 4; arc_mb_quad(b, l[i], l[j], m[j], m[i]); arc_mb_quad(b, m[i], m[j], t[j], t[i]); }
    arc_mb_quad(b, t[0], t[1], t[2], t[3]);
}
static void build_hole(int hole) {
    static const uint32_t grass[2] = { 0x6CBE46, 0x5FB03C }, sand[2] = { 0xF2D694, 0xEACB84 }, ramp[2] = { 0x4FA446, 0x479A3E };
    if (built == hole) return;
    if (built >= 0) arc_mesh_destroy(m_island);
    built = hole; arc_mesh_builder *b = arc_mb_begin();
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) {
        char c = cell(hole, x, z); if (sea_at(c)) continue;
        float fx = (float)x, fz = (float)z; int k = (x + z) & 1;
        arc_mb_color(b, 0xF4E2B0); slab(b, fx - 0.55f, fz - 0.55f, fx + 1.55f, fz + 1.55f, SEA - 0.9f, SEA - 0.22f + 0.002f * (float)((x * 3 + z * 5) % 7), 0.02f);   /* the sandy shelf under the waves */
        for (int s = 0; s < 4; s++) {   /* earth, with a grass lip, where the sea begins */
            static const int DX[] = { 0, 1, 0, -1 }, DZ[] = { 1, 0, -1, 0 }; if (!sea_at(cell(hole, x + DX[s], z + DZ[s]))) continue;
            arc_v3 p = v3(fx + (s == 1 || s == 2 ? 1.0f : 0.0f), 0, fz + (s == 0 || s == 1 ? 1.0f : 0.0f)), q = v3(fx + (s == 0 || s == 1 ? 1.0f : 0.0f), 0, fz + (s == 0 || s == 3 ? 1.0f : 0.0f));
            arc_v3 p1 = p, q1 = q, p2 = p, q2 = q; p1.y = q1.y = -0.16f; p2.y = q2.y = SEA - 0.5f;
            arc_mb_color(b, 0x4F9A38); arc_mb_quad(b, p1, q1, q, p); arc_mb_color(b, k ? 0xA9744A : 0x9C6A42); arc_mb_quad(b, p2, q2, q1, p1);
        }
        if (c == '#') { arc_mb_color(b, k ? 0xF2DDBB : 0xE4CDA6); slab(b, fx + 0.01f, fz + 0.01f, fx + 0.99f, fz + 0.99f, 0, 0.42f, 0.09f); continue; }
        arc_mb_color(b, c == ',' ? sand[k] : strchr("^v<>", c) ? ramp[k] : c == 'J' ? 0xFF9A3C : grass[k]);
        arc_mb_quad(b, v3(fx, 0, fz + 1), v3(fx + 1, 0, fz + 1), v3(fx + 1, 0, fz), v3(fx, 0, fz));
    }
    m_island = arc_mb_finish(b, 0, 0); arc_mesh_set_name(m_island, "island");
}
static arc_mesh lathe(uint32_t rgb, const arc_v2 *p, int n, float smooth) { arc_mesh_builder *b = arc_mb_begin(); arc_mb_color(b, rgb); arc_mb_lathe(b, p, n, 28, true); return arc_mb_finish(b, smooth, 0); }
static void make_meshes(void) {
    m_ball = arc_mesh_sphere(0xFFFFFF, 24); arc_mesh_set_name(m_ball, "ball"); m_dot = arc_mesh_sphere(0xFFFFFF, 10); arc_mesh_set_name(m_dot, "dot");
    m_cup = lathe(0x1C2A1C, (arc_v2[]){ { CUP, 0 }, { CUP, 0.012f } }, 2, 0); arc_mesh_set_name(m_cup, "cup"); m_ring = lathe(0xFFFFFF, (arc_v2[]){ { CUP + 0.05f, 0 }, { CUP + 0.05f, 0.008f } }, 2, 0); arc_mesh_set_name(m_ring, "ring");
    m_pole = lathe(0xFFFFFF, (arc_v2[]){ { 0.035f, 0 }, { 0.03f, 1.9f } }, 2, 60); arc_mesh_set_name(m_pole, "flag");
    m_bumper = lathe(0xFFFFFF, (arc_v2[]){ { 0.3f, 0 }, { 0.3f, 0.16f }, { 0.42f, 0.24f }, { 0.42f, 0.34f }, { 0.34f, 0.46f }, { 0.16f, 0.54f }, { 0.001f, 0.56f } }, 7, 50); arc_mesh_set_name(m_bumper, "bumper");
    m_islet = lathe(0xF4E2B0, (arc_v2[]){ { 1.9f, -0.5f }, { 1.5f, 0 }, { 0.9f, 0.3f }, { 0.001f, 0.42f } }, 4, 50); arc_mesh_set_name(m_islet, "islet");
    arc_mesh_builder *b = arc_mb_begin(); arc_mb_color(b, 0xFF4560); arc_mb_tri(b, v3(0, 1.9f, 0), v3(0, 1.35f, 0), v3(0.8f, 1.62f, 0)); arc_mb_tri(b, v3(0, 1.9f, 0), v3(0.8f, 1.62f, 0), v3(0, 1.35f, 0)); m_flag = arc_mb_finish(b, 0, 0);
    b = arc_mb_begin(); for (int i = 0; i < 6; i++) { arc_mb_color(b, i & 1 ? 0xFFFFFF : 0xFF5A4A); arc_mb_box(b, v3(-0.75f + 0.25f * (float)i, 0.02f, -0.16f), v3(-0.5f + 0.25f * (float)i, 0.5f, 0.16f)); } m_gate = arc_mb_finish(b, 0, 0); arc_mesh_set_name(m_gate, "gate");
    b = arc_mb_begin(); arc_mb_color(b, 0xFFFFFF); for (int s = -1; s <= 1; s += 2) { float f = (float)s * 0.3f; arc_v3 p[4] = { v3(0, 0, -0.22f), v3(f, 0, 0.1f), v3(f, 0, 0.26f), v3(0, 0, -0.06f) }; if (s > 0) arc_mb_quad(b, p[3], p[2], p[1], p[0]); else arc_mb_quad(b, p[0], p[1], p[2], p[3]); } m_arrow = arc_mb_finish(b, 0, 0); arc_mesh_set_name(m_arrow, "arrow");
    m_palm = arc_plant_make(&(arc_plant_desc){ .kind = ARC_PLANT_PALM, .seed = 4 }); arc_mesh_set_name(m_palm, "palm");
}
static void init(void) {
    POWER = arc_var("power", &v_power, 14); FRICTION = arc_var("friction", &v_friction, 2.4f);
    font = arc_font_load("assets/fonts/fredoka_sdf48.arcf"); make_meshes();
    s_putt = arc_sound_make(&(arc_sfx){ ARC_WAVE_TRIANGLE, 620, 180, 0.001f, 0.01f, 0.09f, 0.9f, 0, 0, 0 }); s_wall = arc_sound_make(&(arc_sfx){ ARC_WAVE_TRIANGLE, 300, 120, 0.001f, 0.01f, 0.08f, 0.9f, 0, 0, 0 });
    s_bump = arc_sound_make(&(arc_sfx){ ARC_WAVE_SINE, 320, 960, 0.002f, 0.04f, 0.18f, 0.7f, 0, 0, 0 }); s_jump = arc_sound_make(&(arc_sfx){ ARC_WAVE_SINE, 260, 900, 0.01f, 0.1f, 0.25f, 0.6f, 0, 0, 0 });
    s_cup = arc_sound_make(&(arc_sfx){ ARC_WAVE_SINE, 880, 440, 0.002f, 0.05f, 0.3f, 0.8f, 0, 18, 0.5f }); s_splash = arc_sound_make(&(arc_sfx){ ARC_WAVE_NOISE, 2400, 300, 0.01f, 0.1f, 0.5f, 0.7f, 0, 0, 0 });
    s_tap = arc_sound_make(&(arc_sfx){ ARC_WAVE_SINE, 700, 900, 0.002f, 0.015f, 0.05f, 0.6f, 0, 0, 0 }); s_win = arc_sound_load("assets/sfx/win.mp3");
    music = arc_music_load("assets/music/music.opus"); arc_music_play(music, true);
    arc_arena *a = arc_frame(); size_t n = 0; const uint8_t *d = arc_load("pocket_putt", a, &n); if (d && n == sizeof S) memcpy(&S, d, sizeof S);
    if (S.version != 1) memset(&S, 0, sizeof S);
    set_music(); arc_set_post(&(arc_post){ .bloom = 0.25f, .bloom_threshold = 1.3f, .contrast = 0.08f, .vignette = 0.15f, .fxaa = true });
    start_hole(open_holes() - 1); go(TITLE); G.yaw = -0.5f;
}
static void place_camera(void) {
    arc_rectf a = arc_safe_area(); float H = (float)arc_height(), fov = 0.62f, t = tanf(fov / 2), aspect = a.w / arc_maxf(H, 1);
    float d = arc_maxf((half.x + 1.2f) / (t * aspect) + 3, (half.y + 1.6f) * 0.92f / t) * G.zoom, pitch = G.phase == TITLE ? 0.62f : 0.95f;   /* the whole width of a hole, on a tall screen or a wide one */
    arc_v3 to = v3(G.look[0], 0, G.look[1]); arc_camera cam = { { to.x + sinf(G.yaw) * cosf(pitch) * d, sinf(pitch) * d, to.z + cosf(G.yaw) * cosf(pitch) * d }, to, { 0, 1, 0 }, fov, 0, 0.5f, 220 };
    arc_set_camera(&cam);
}
static void draw_dots(void) {   /* the shot, run ahead on a copy of the ball: about the first second of it */
    float dx, dz, power; if (!shot(&dx, &dz, &power)) return;
    Ball b = G.b; float v = 1.2f + powf(power, 1.25f) * *POWER; b.vx = dx * v; b.vz = dz * v;
    uint32_t rgb = power < 0.5f ? mix(0xFFFFFF, 0xFFD23C, power * 2) : mix(0xFFD23C, 0xFF4A3C, power * 2 - 1);
    for (int i = 1, last = 14 + (int)(34 * power); i <= last; i++) {
        int ev = step_ball(&b, G.hole, G.clock + i); if (ev & (EV_SUNK | EV_FALL)) break;
        if (i % 3 == 0) { float s = 0.17f * (1.1f - 0.7f * (float)i / (float)last); arc_draw_mesh_ex(m_dot, arc_m4_trs_y(v3(b.x, b.y + 0.12f, b.z), 0, v3(s, s, s)), rgb, 0.6f); }
    }
}
static void draw_world(float alpha) {
    float t = ((float)G.clock + alpha) * arc_dt(); build_hole(G.hole); find_things(G.hole); place_camera();
    arc_set_light(arc_v3_make(-0.45f, 1, 0.35f), 0xE2D2B4, 0x5E6E86); arc_set_sky(0x3FA9E8, 0xBDEBFA); arc_set_fog(0xA8E0F4, 40, 130); arc_set_shadows(v3(G.look[0], 0, G.look[1]), 11, 1024);
    arc_draw_mesh(m_island, arc_m4_identity(), 0xFFFFFF);
    for (int z = 0; z < MH; z++) for (int x = 0; x < MW; x++) {
        char c = cell(G.hole, x, z); const char *k = c == 'J' ? "^" : c && strchr("^<v>", c) ? arc_fmt("%c", c) : NULL; if (!k) continue;
        float yaw = *k == '^' ? 0 : *k == '<' ? 1.5708f : *k == 'v' ? 3.14159f : -1.5708f, f = part_of(t * 0.9f) - 0.5f, glow = 1 - 2 * fabsf(f);
        arc_draw_mesh_ex(m_arrow, arc_m4_trs_y(v3((float)x + 0.5f - sinf(yaw) * f * 0.5f, 0.02f, (float)z + 0.5f - cosf(yaw) * f * 0.5f), yaw, v3(1, 1, 1)), mix(c == 'J' ? 0xFF9A3C : 0x4FA446, 0xFFFFFF, glow * 0.8f), 0.3f * glow);
    }
    arc_draw_mesh(m_ring, arc_m4_trs_y(v3(cup.x, 0.004f, cup.y), 0, v3(1, 1, 1)), 0xFFFFFF); arc_draw_mesh(m_cup, arc_m4_trs_y(v3(cup.x, 0.006f, cup.y), 0, v3(1, 1, 1)), 0xFFFFFF);
    float near_ = sqrtf((G.b.x - cup.x) * (G.b.x - cup.x) + (G.b.z - cup.y) * (G.b.z - cup.y)), lift = G.phase == SUNK ? 2.5f * arc_ease_out_cubic(arc_clampf((float)G.t / 30, 0, 1)) : 0.9f * arc_clampf(1.6f - near_, 0, 1);   /* the flag makes way */
    arc_draw_mesh(m_pole, arc_m4_trs_y(v3(cup.x, lift, cup.y), 0, v3(1, 1, 1)), 0xFFFFFF); arc_draw_mesh_ex(m_flag, arc_m4_trs_y(v3(cup.x, lift, cup.y), 0.35f * sinf(t * 2.2f) + G.yaw, v3(1, 1, 1)), 0xFFFFFF, 0.45f);
    for (int i = 0; i < nbumper; i++) { float k = G.bump[i]; arc_draw_mesh_ex(m_bumper, arc_m4_trs_y(v3(bumper[i].x, 0, bumper[i].y), 0, v3(1 + 0.25f * k, 1 - 0.3f * k, 1 + 0.25f * k)), i & 1 ? 0x38C0E8 : 0xFF5A78, 0.9f * k); }
    for (int i = 0; i < nmover; i++) arc_draw_mesh(m_gate, arc_m4_trs_y(v3(gate_x(i, G.clock, NULL), 0, mover[i].y), 0, v3(1, 1, 1)), 0xFFFFFF);
    static const float PALM[6][3] = { { -4.5f, 3, 0.9f }, { 15.5f, 1, 1.1f }, { 16.5f, 13, 0.8f }, { -5.5f, 15, 1.1f }, { 17.5f, 7, 1 }, { -7.5f, 8.5f, 1.1f } };
    for (int i = 0; i < 6; i++) { float s = PALM[i][2]; arc_v3 p = v3(PALM[i][0], SEA - 0.05f, PALM[i][1]); arc_draw_mesh(m_islet, arc_m4_trs_y(p, (float)i, v3(s, s, s)), 0xFFFFFF); p.y += 0.35f * s; arc_draw_mesh(m_palm, arc_m4_trs_y(p, (float)i * 2.1f, v3(0.55f * s, 0.55f * s, 0.55f * s)), 0xFFFFFF); }
    if (G.phase != SPLASH) {
        arc_v3 p = arc_v3_lerp(v3(G.was[0], G.was[1], G.was[2]), v3(G.b.x, G.b.y, G.b.z), alpha); float s = 2 * BR;
        if (G.phase == SUNK) { float k = arc_clampf((float)G.t / 12, 0, 1); s *= 1 - k; p.y -= 0.1f * k; }
        if (s > 0.01f) arc_draw_mesh(m_ball, arc_m4_trs_y(v3(p.x, p.y + s / 2, p.z), 0, v3(s, s, s)), 0xFFFFFF);
        if (G.phase == AIM && !G.aim) { float k = part_of(t * 0.8f), r = (0.25f + 0.45f * k) / (CUP + 0.05f); arc_draw_mesh_alpha(m_ring, arc_m4_trs_y(v3(p.x, 0.02f, p.z), 0, v3(r, 1, r)), 0xFFFFFF, 0.5f * (1 - k)); }   /* your turn */
    }
    draw_dots();
    arc_water w = arc_water_default(); w.level = SEA; w.x0 = w.z0 = -150; w.x1 = w.z1 = 160; w.deep = 1.4f; w.shallow_rgb = 0x6FE6DC; w.deep_rgb = 0x1E9CD0; w.foam_width = 0.22f; w.wave_scale = 0.8f; w.wave_strength = 0.22f; w.reflect = 0.3f;
    arc_draw_water(&w); arc_draw_particles();
}
/* a rounded box; the corners are fans */
static void pill(float x, float y, float w, float h, float r, uint32_t argb) {
    enum { N = 7 }; arc_vertex2d v[4 * N * 3]; arc_v2 p[4 * N], c = arc_v2_make(x + w / 2, y + h / 2); r = arc_minf(r, arc_minf(w, h) / 2);
    for (int q = 0; q < 4; q++) for (int i = 0; i < N; i++) { float a = ((float)q + (float)i / (N - 1)) * 1.5708f; p[q * N + i] = arc_v2_make((q == 0 || q == 3 ? x + w - r : x + r) + cosf(a) * r, (q < 2 ? y + h - r : y + r) + sinf(a) * r); }
    for (int i = 0; i < 4 * N; i++) { arc_v2 d = p[(i + 1) % (4 * N)]; v[i * 3] = (arc_vertex2d){ c.x, c.y, 0, 0, argb }; v[i * 3 + 1] = (arc_vertex2d){ p[i].x, p[i].y, 0, 0, argb }; v[i * 3 + 2] = (arc_vertex2d){ d.x, d.y, 0, 0, argb }; }
    arc_draw_triangles2d((arc_texture){ 0 }, v, 4 * N * 3);
}
static void text(float x, float y, float size, uint32_t rgb, const char *s) {   /* centred; size in U */
    float k = size * U / (float)arc_font_size(font); arc_font_draw_aligned(font, x, y - size * U * 0.5f, k, rgb, ARC_TEXT_CENTER | ARC_TEXT_SHADOW, s);
}
static void star(float x, float y, float r, uint32_t argb) {
    arc_vertex2d v[30]; for (int i = 0; i < 10; i++) { for (int e = 0; e < 2; e++) { float a = (float)(i + e) * 0.628319f - 1.5708f, q = (i + e) & 1 ? r * 0.45f : r; v[i * 3 + 1 + e] = (arc_vertex2d){ x + cosf(a) * q, y + sinf(a) * q, 0, 0, argb }; } v[i * 3] = (arc_vertex2d){ x, y, 0, 0, argb }; }
    arc_draw_triangles2d((arc_texture){ 0 }, v, 30);
}
static void draw_ui(void) {
    Btn b[12]; int nb = buttons(b); arc_rectf a = arc_safe_area(); float cx = a.x + a.w / 2, W = (float)arc_width(), H = (float)arc_height(); const Hole *h = &COURSE[G.hole];
    if (G.phase == PICK || G.phase == CARD) arc_draw_rect(0, 0, W, H, arc_rgba(0x0C4A6E, 0.6f));
    if (G.phase == TITLE) { float bob = 0.1f * U * sinf((float)G.clock * 0.04f); text(cx, a.y + 3.3f * U + bob, 1.9f, 0xFFFFFF, "POCKET"); text(cx, a.y + 4.9f * U + bob, 1.9f, 0xFFD23C, "PUTT"); }
    else if (G.phase == PICK) text(cx, a.y + 1.7f * U, 1.1f, 0xFFFFFF, "PICK A HOLE");
    else if (G.phase == CARD) {
        int par, total = round_total(&par); text(cx, a.y + 1.6f * U, 1.1f, 0xFFFFFF, "SCORE CARD"); float y0 = a.y + 3.0f * U, step = arc_minf(1.0f * U, (a.h - 8 * U) / HOLES);
        pill(cx - 4.1f * U, y0 - 0.6f * U, 8.2f * U, step * HOLES + 0.2f * U, 0.5f * U, arc_rgba(0xFFFFFF, 0.14f));
        for (int i = 0; i < HOLES; i++) { float y = y0 + (float)i * step; text(cx - 3.4f * U, y, 0.6f, 0xBFE8F8, arc_fmt("%d", i + 1)); text(cx - 0.6f * U, y, 0.45f, 0xFFFFFF, COURSE[i].name); text(cx + 2.3f * U, y, 0.5f, 0xBFE8F8, arc_fmt("par %d", COURSE[i].par)); text(cx + 3.5f * U, y, 0.7f, G.score[i] && G.score[i] <= COURSE[i].par ? 0xFFD23C : 0xFFFFFF, G.score[i] ? arc_fmt("%d", G.score[i]) : "-"); }
        text(cx, y0 + step * HOLES + 0.7f * U, 0.9f, 0xFFD23C, total == par ? arc_fmt("%d, LEVEL PAR", total) : arc_fmt("%d, %d %s PAR", total, abs(total - par), total < par ? "UNDER" : "OVER"));
    } else {
        text(cx, a.y + 0.75f * U, 0.75f, 0xFFFFFF, arc_fmt("HOLE %d", G.hole + 1)); text(cx, a.y + 1.5f * U, 0.5f, 0xFFF0B0, arc_fmt("PAR %d   SHOTS %d", h->par, G.strokes));
        if (G.phase == AIM && G.strokes == 0 && !G.aim) { float k = arc_clampf((float)G.t / 20, 0, 1) * arc_clampf((float)(130 - G.t) / 15, 0, 1); if (k > 0) text(cx, a.y + 2.9f * U, 0.8f * k, 0xFFFFFF, h->name); if (G.hole < 2) text(cx, a.y + a.h - 1.5f * U, 0.55f, 0xFFFFFF, "Pull back anywhere, let go"); }
        if (G.phase == SPLASH) text(cx, a.y + 3.2f * U, 1.1f, 0xFFFFFF, "SPLASH!  +1");
        float dx, dz, power; if (shot(&dx, &dz, &power)) {   /* how hard: a bar by the thumb, moved aside */
            float bw = 0.4f * U, bh = 3.2f * U, bx = G.from[0] < W / 2 ? a.x + a.w - 1.0f * U : a.x + 0.6f * U, by = a.y + a.h - bh - 1.5f * U;
            pill(bx, by, bw, bh, bw, arc_rgba(0x0C4A6E, 0.5f)); pill(bx, by + bh * (1 - power), bw, arc_maxf(bh * power, bw), bw, 0xFF000000u | (power < 0.5f ? mix(0xFFFFFF, 0xFFD23C, power * 2) : mix(0xFFD23C, 0xFF4A3C, power * 2 - 1)));
        }
        if (G.phase == SUNK) {
            float k = arc_ease_out_back(arc_clampf((float)(G.t - 12) / 22, 0, 1)); if (G.t < 12) k = 0;
            if (k > 0) { text(cx, a.y + 3.4f * U, 1.25f * k, 0xFFD23C, word_for(G.strokes, h->par)); int n = stars_for(G.hole, G.strokes);
                for (int i = 0; i < 3; i++) { float s = arc_ease_out_back(arc_clampf((float)(G.t - 26 - 8 * i) / 16, 0, 1)); star(cx + (float)(i - 1) * 1.7f * U, a.y + 5.1f * U, 0.75f * U, arc_rgba(0x0C4A6E, 0.5f)); if (i < n && s > 0) star(cx + (float)(i - 1) * 1.7f * U, a.y + 5.1f * U, 0.68f * U * s, 0xFFFFD23C); }
                if (G.is_best && G.t > 50) text(cx, a.y + 6.4f * U, 0.55f, 0xFFFFFF, "YOUR BEST YET"); }
        }
    }
    for (int i = 0; i < nb; i++) {
        bool on = G.held == b[i].id, hole = b[i].id >= B_HOLE, shut = hole && b[i].id - B_HOLE >= open_holes(); float d = on ? 0.06f * U : 0;
        uint32_t face = shut ? arc_rgba(0x0C4A6E, 0.55f) : b[i].main ? 0xFFFFB82E : hole ? 0xFF2FA7D6 : arc_rgba(0x0C4A6E, 0.62f);
        if (!shut && (b[i].main || hole)) pill(b[i].x, b[i].y + 0.1f * U, b[i].w, b[i].h, 0.45f * U, b[i].main ? 0xFFC47A10 : 0xFF1B7BA3);
        pill(b[i].x, b[i].y + d, b[i].w, b[i].h, 0.45f * U, face);
        float mx = b[i].x + b[i].w / 2, my = b[i].y + b[i].h / 2 + d;
        if (!hole) text(mx, my, b[i].main ? 0.85f : b[i].h > 1.2f * U ? 0.65f : 0.45f, 0xFFFFFF, b[i].text);
        else { int n = b[i].id - B_HOLE; text(mx, my - 0.3f * U, 1.1f, shut ? 0x8FB4C4 : 0xFFFFFF, arc_fmt("%d", n + 1)); for (int s = 0; s < 3 && !shut; s++) star(mx + (float)(s - 1) * 0.6f * U, my + 0.8f * U, 0.26f * U, s < stars_for(n, S.best[n]) ? 0xFFFFD23C : arc_rgba(0x0C4A6E, 0.5f)); }
    }
}
static void draw(float alpha) { draw_world(alpha); draw_ui(); }

static void dump(arc_json *j) {
    static const char *const P[] = { "title", "pick", "aim", "roll", "splash", "sunk", "card" }; Btn b[12]; int nb = buttons(b), par, total = round_total(&par);
    arc_json_str_k(j, "phase", P[G.phase]); arc_json_int_k(j, "hole", G.hole + 1); arc_json_int_k(j, "par", COURSE[G.hole].par); arc_json_int_k(j, "strokes", G.strokes); arc_json_int_k(j, "total", total);
    arc_json_num_k(j, "x", G.b.x); arc_json_num_k(j, "y", G.b.y); arc_json_num_k(j, "z", G.b.z); arc_json_num_k(j, "speed", speed_of(&G.b)); arc_json_num_k(j, "cup_x", cup.x); arc_json_num_k(j, "cup_z", cup.y);
    arc_json_bool_k(j, "aiming", G.aim); arc_json_num_k(j, "view", G.yaw * 57.29578f); arc_json_num_k(j, "zoom", G.zoom); arc_json_int_k(j, "best", S.best[G.hole]); arc_json_int_k(j, "open", open_holes()); arc_json_bool_k(j, "sound", !S.quiet);
    arc_json_arr_k(j, "buttons"); for (int i = 0; i < nb; i++) { arc_json_obj(j); arc_json_str_k(j, "text", b[i].id >= B_HOLE ? arc_fmt("%d", b[i].id - B_HOLE + 1) : b[i].text); arc_json_num_k(j, "x", b[i].x + b[i].w / 2); arc_json_num_k(j, "y", b[i].y + b[i].h / 2); arc_json_end(j); } arc_json_end(j);
}
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "hole") && argc >= 1) { start_hole(atoi(argv[0]) - 1); return true; }
    if (!strcmp(name, "putt") && argc >= 2) { if (G.phase != AIM) return false; float r = (float)atof(argv[0]) * 0.0174533f; putt(sinf(r), -cosf(r), (float)atof(argv[1])); return true; }
    if (!strcmp(name, "tp") && argc >= 2) { rest_at((float)atof(argv[0]), (float)atof(argv[1])); go(AIM); return true; }
    if (!strcmp(name, "view") && argc >= 2) { G.yaw = (float)atof(argv[0]) * 0.0174533f; G.zoom = (float)atof(argv[1]); return true; }
    return false;
}
static size_t save_state(void *buf, size_t cap) { if (cap >= sizeof G) memcpy(buf, &G, sizeof G); return sizeof G; }
static bool load_state(const void *buf, size_t size) { if (size != sizeof G) return false; memcpy(&G, buf, sizeof G); return true; }

arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "{title}", .width = 540, .height = 960, .clear_color = 0x6CCBEA, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command,
                      .save_state = save_state, .load_state = load_state };   /* taller than wide: an upright game on a phone */
}
