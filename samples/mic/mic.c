/* ARC microphone sample (0.10.86): hear yourself as others in a voice chat would. M turns the microphone on and off. Hold SPACE and talk, let go: it
 * comes back packed by arc_speech at the chosen size, with some packets lost if you like. LEFT / RIGHT: kbit/s, UP / DOWN: how much is lost.
 * Try it without a microphone: --voice-mic tone:440 or --voice-mic FILE.wav */
#include "arc.h"
#include <stdlib.h>
#include <string.h>
#define MOST 1000   /* 20 seconds */

static const int KBPS[] = { 12, 16, 24, 32, 48, 64 }, LOSS[] = { 0, 2, 5, 10, 20 };
static int kb = 3, loss, frames, at, bytes, waiting; static bool talking; static float heard;
static uint8_t packet[MOST][320]; static int16_t pcm[ARC_SPEECH_FRAME]; static arc_speech codec; static arc_stream out; static arc_rng dice;

static void start(void) { arc_speech_destroy(codec); codec = arc_speech_create(KBPS[kb]); frames = at = waiting = 0; talking = true; arc_stream_clear(out); int16_t old[960]; while (arc_mic_read(old, 960) == 960) { } }
static void init(void) { out = arc_stream_create(48000, 1); arc_stream_set_bus(out, ARC_BUS_VOICE); arc_rng_seed(&dice, 1, 1); codec = arc_speech_create(32); }
static void tick(void) {
    arc_mic_state s = arc_mic_status();
    if (arc_key_pressed(ARC_KEY_M)) { if (s == ARC_MIC_READY || s == ARC_MIC_ASKING) arc_mic_close(); else arc_mic_open(); }
    if (!talking) {
        kb = arc_clampi(kb + arc_key_pressed(ARC_KEY_RIGHT) - arc_key_pressed(ARC_KEY_LEFT), 0, 5); loss = arc_clampi(loss + arc_key_pressed(ARC_KEY_UP) - arc_key_pressed(ARC_KEY_DOWN), 0, 4);
        if (arc_key_pressed(ARC_KEY_SPACE)) { if (s == ARC_MIC_READY) start(); else if (s != ARC_MIC_ASKING) arc_mic_open(); }
    }
    if (talking) {   /* whole frames only: the rest waits in pcm */
        int n; while (frames < MOST && (n = arc_mic_read(pcm + waiting, ARC_SPEECH_FRAME - waiting)) > 0) { waiting += n; if (waiting == ARC_SPEECH_FRAME) { waiting = 0; bytes = arc_speech_encode(codec, pcm, packet[frames], 320); if (bytes) frames++; } }
        if (!arc_key_down(ARC_KEY_SPACE) || frames == MOST || s != ARC_MIC_READY) { talking = false; arc_speech_reset(codec); }
    } else if (at < frames && arc_stream_queued(out) < 0.15f) {
        for (int k = 0; k < 4 && at < frames; k++, at++) {
            int16_t v[ARC_SPEECH_FRAME]; arc_speech_decode(codec, at && arc_rng_float(&dice) * 100 < (float)LOSS[loss] ? NULL : packet[at], bytes, v); arc_stream_push(out, v, ARC_SPEECH_FRAME);
            float top = 0; for (int i = 0; i < ARC_SPEECH_FRAME; i++) top = arc_maxf(top, fabsf((float)v[i]) / 32768); heard = arc_maxf(heard * 0.8f, top);
        }
    } else if (at >= frames) heard *= 0.9f;
}
static void line(float y, float s, uint32_t rgb, const char *t) { arc_draw_text_ex((float)arc_width() / 2, y, s, rgb, ARC_TEXT_CENTER, t); }
static void draw(float a) {
    (void)a; static const char *const SAY[] = { "M  TURN THE MICROPHONE ON", "WAITING FOR YOUR PERMISSION", "", "THE MICROPHONE WAS REFUSED", "NO MICROPHONE FOUND", "NO MICROPHONE HERE" };
    float w = (float)arc_width(), h = (float)arc_height(), bw = w * 0.5f, x = (w - bw) / 2, level = arc_mic_level(); arc_mic_state s = arc_mic_status();
    arc_draw_rect(0, 0, w, h, 0xFF14181E); line(h * 0.12f, 4, 0xFFFFFF, "HEAR YOURSELF");
    line(h * 0.30f, 2, s > ARC_MIC_READY ? 0xFF8060 : 0xD0D8E0, s != ARC_MIC_READY ? SAY[s] : talking ? "TALKING... LET GO TO HEAR IT" : at < frames ? "THIS IS WHAT OTHERS HEAR" : "HOLD SPACE AND TALK");
    arc_draw_rect(x, h * 0.42f, bw, 24, 0xFF2A323C); arc_draw_rect(x, h * 0.42f, bw * level, 24, level > 0.95f ? 0xFFE05040 : talking ? 0xFF50D080 : 0xFF5080B0);
    line(h * 0.56f, 2, 0xD0D8E0, arc_fmt("LEFT RIGHT  %d KBIT/S     UP DOWN  %d%% LOST", KBPS[kb], LOSS[loss]));
    if (frames) line(h * 0.66f, 2, 0x8894A0, arc_fmt("%.1f SECONDS IN %d BYTES", (double)frames * 0.02, frames * bytes));
}
static void dump(arc_json *j) { arc_json_int_k(j, "frames", frames); arc_json_int_k(j, "played", at); arc_json_int_k(j, "bytes", bytes); arc_json_num_k(j, "heard", heard); }
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "ARC microphone", .width = 960, .height = 540, .init = init, .tick = tick, .draw = draw, .dump = dump }; }
