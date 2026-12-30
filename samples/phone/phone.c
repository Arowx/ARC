/* ARC sample: everything a phone brings (0.11.0, docs/ANDROID.md): the notch, the keyboard, rumble, gamepads, the microphone. On a phone: build.bat android phone. On a PC:
 *   build.bat phone --size 1600x720 --safe-area 80,0,0,0 --pretend-keyboard 380 --do touch_pad on */
#include "../../include/arc.h"
#include <stdio.h>

typedef struct { float x, y; char name[24], chat[32]; int presses; bool mic; float level; } Game;
static Game G;

static void tick(void) {
    arc_rectf s = arc_safe_area(); float k = arc_ui_scale_auto(900, 420, 0.8f, 4);
    G.x += arc_pad_axis(ARC_AXIS_LX) * 0.012f; G.y += arc_pad_axis(ARC_AXIS_LY) * 0.012f * s.w / arc_maxf(s.h, 1); G.x = arc_clampf(G.x, 0, 1); G.y = arc_clampf(G.y, 0, 1);
    if (arc_pad_pressed(0, ARC_PAD_A)) { G.presses++; arc_pad_rumble(0, 0.3f, 0.6f, 0.15f); }
    if (arc_pad_pressed(0, ARC_PAD_B)) { G.presses++; arc_pad_rumble(0, 1, 1, 0.8f); }
    if (G.mic) { static int16_t pcm[4800]; while (arc_mic_read(pcm, 4800) > 0) { } G.level = arc_mic_level(); }
    static const char *const MIC[] = { "off", "the phone asks", "on", "not allowed", "there is none", "not here" };
    arc_ui_begin_anchored("Phone", ARC_ANCHOR_TOP, 0, 8 * k, 400, 0);
    arc_ui_text("Name", G.name, sizeof G.name);
    if (arc_ui_button(G.mic ? "Microphone off" : "Microphone on")) { G.mic = !G.mic; if (G.mic) arc_mic_open(); else { arc_mic_close(); G.level = 0; } }
    arc_ui_progress(G.level, MIC[arc_mic_status()]);
    arc_ui_label(arc_fmt("%d x %d, safe %.0f %.0f %.0f %.0f", arc_width(), arc_height(), (double)s.x, (double)s.y, (double)s.w, (double)s.h));
    arc_ui_label(arc_fmt("%s: it shakes (%d)", arc_touch_pad_shown() ? "on-screen gamepad" : arc_pad_count() ? "a real gamepad" : "no gamepad", G.presses));
    arc_ui_end();
    arc_ui_begin("Low down", s.x + s.w * 0.36f, (float)arc_height() * 0.74f, 240); arc_ui_text("Chat", G.chat, sizeof G.chat); arc_ui_end();   /* the keyboard would cover it: it moves up */
}
static void draw(float alpha) {
    (void)alpha; arc_rectf s = arc_safe_area(); float b = (float)arc_height() / 40;
    arc_draw_rect(0, 0, (float)arc_width(), (float)arc_height(), 0xFF402028); arc_draw_rect(s.x, s.y, s.w, s.h, 0xFF182030);   /* red: under the notch or the keyboard */
    arc_draw_rect(s.x + G.x * (s.w - 2 * b), s.y + G.y * (s.h - 2 * b), 2 * b, 2 * b, 0xFFFFC040);
}
static void init(void) { G.x = 0.2f; G.y = 0.6f; arc_touch_pad_label(ARC_PAD_A, "TAP"); arc_touch_pad_label(ARC_PAD_B, "BUZZ"); }
static void dump(arc_json *j) { arc_json_num_k(j, "x", G.x); arc_json_num_k(j, "y", G.y); arc_json_str_k(j, "name", G.name); arc_json_str_k(j, "chat", G.chat); arc_json_int_k(j, "presses", G.presses); }

arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "Phone", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .dump = dump };
}
