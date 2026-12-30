/* ARC 0.10.75 leaving parts of ARC out of a build (web pages above all: docs/WEB.md, section 6). Included by arc.c when any of these is defined:
 *   ARC_NO_AGENT   agent commands but set, get, vars, quit and the game's own; dumps, console, timeline, rewinding, captures, sessions, inspector
 *   ARC_NO_SOFT    the software renderer and the custom shaders' interpreter (what --headless draws with)
 *   ARC_NO_NET     networking and rollback (arc_net_*)
 *   ARC_NO_EDITOR  the level editor (arc_editor_*); arc_level stays
 *   ARC_NO_OPUS, ARC_NO_MP3   that sound format
 *   ARC_NO_MIC     the microphone and the speech codec (arc_mic_*, arc_speech_*)
 *   ARC_LEAN       all of them. tools/web_lean.py picks the ones a game can do without (build.sh / build.bat web-lean).
 * The module isn't compiled at all; the stand-ins here answer the engine's own calls. A game that calls a part it left out doesn't link: the linker
 * names the function. */
#if defined(ARC_NO_AGENT)
#undef printf
int arc__printf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); int r = vprintf(fmt, ap); va_end(ap); return r; }
#define printf arc__printf
bool arc__con_key(arc_key k, bool down) { (void)k; (void)down; return false; }
bool arc__con_char(uint32_t cp) { (void)cp; return false; }
bool arc__con_wheel(float steps) { (void)steps; return false; }
bool arc__con_enabled(void) { return false; }
bool arc__con_hold(void) { return false; }
void arc__con_start(bool on) { (void)on; }
void arc__con_render(void) {}
void arc_console_open(bool open) { (void)open; }
bool arc_console_is_open(void) { return false; }
#endif
#if defined(ARC_NO_SOFT)
static bool lean_soft_init(void) { printf("ARC error this build has no software renderer (ARC_NO_SOFT): --headless needs one\n"); return false; }
const arc__backend arc__backend_soft = { .name = "none", .init = lean_soft_init };
#endif
#if defined(ARC_NO_EDITOR)
bool arc__editor_tick(void) { return false; }
void arc__editor_render(void) {}
size_t arc__editor_state(arc_writer *w) { (void)w; return 0; }
bool arc__editor_state_read(arc_reader *r, bool commit) { (void)r; (void)commit; return true; }
void arc__editor_command(int argc, const char **argv) { (void)argc; (void)argv; printf("ARC error editor: left out of this build (ARC_NO_EDITOR)\n"); }
void arc__editor_dump_json(arc_json *j) { (void)j; }
void arc__editor_level_reloaded(arc_level *l) { (void)l; }
void arc_scene_edit(const arc_scene_edit_desc *d) { (void)d; }   /* 0.10.89: a game may leave its call in: scenes work, F2 does nothing */
void arc_scene_edit_open(bool on) { (void)on; }
bool arc_scene_editing(void) { return false; }
bool arc_scene_edit_save(void) { return false; }
void arc_scene_edit_end(void) {}
bool arc__scene_edit_tick(void) { return false; }
void arc__scene_edit_draw_begin(void) {}
void arc__scene_edit_draw_end(void) {}
void arc__scene_edit_draw(const arc_scene *s) { (void)s; }
void arc__scene_edit_render(void) {}
bool arc__scene_edit_hides(const arc_scene *s, int id) { (void)s; (void)id; return false; }
size_t arc__scene_edit_state(arc_writer *w) { return w->len; }
bool arc__scene_edit_state_read(arc_reader *r, bool commit) { (void)r; (void)commit; return true; }
bool arc__scene_edit_begun(void) { return false; }
void arc__scene_edit_command(int argc, const char **argv) { (void)argc; (void)argv; }
void arc__scene_edit_dump_json(arc_json *j) { (void)j; }
void arc__scene_edit_gone(const arc_scene *s) { (void)s; }
void arc__scene_edit_reloaded(arc_scene *s) { (void)s; }
#endif
#if defined(ARC_NO_NET)
bool arc__net_in_session(void) { return false; }
void arc__net_frame(void) {}
void arc__net_ask_ui(void) {}
void arc__net_tick_begin(void) {}
bool arc__net_waiting(void) { return false; }
void arc__net_agent(int argc, const char **argv, const char *line) { (void)argc; (void)argv; (void)line; printf("ARC error net: left out of this build (ARC_NO_NET)\n"); }
void arc__net_dump_json(arc_json *j) { (void)j; }
void arc__net_startup(void) {}
void arc__net_shutdown(void) {}
void arc__net_rec_open(const char *rec_path) { (void)rec_path; }
void arc__net_replay_open(const char *replay_path) { (void)replay_path; }
size_t arc__net_state(arc_writer *w) { (void)w; return 0; }
bool arc__net_state_read(arc_reader *r, bool commit) { (void)r; (void)commit; return true; }
int  arc__rb_mode(void) { return 0; }
int  arc__rb_before_tick(void) { return 0; }
void arc__rb_new_tick(void) {}
void arc__rb_after_tick(void) {}
void arc__rb_tick_begin(void) {}
bool arc__rb_event(const char *name, const char *body) { (void)name; (void)body; return false; }
bool arc__rb_live_match(void) { return false; }
int  arc__rb_fps_line(char *out, size_t n) { if (n) out[0] = 0; return 0; }
void arc__rb_startup(void) {}
int  arc__rb_sound_gate(uint32_t snd, arc_voice *prev) { (void)snd; (void)prev; return -1; }
void arc__rb_sound_voice(arc_voice v) { (void)v; }
#endif
#if defined(ARC_NO_MIC)
void arc__mic_tick(float dt) { (void)dt; }
void arc__mic_dump(arc_json *j) { (void)j; }
void arc__mic_shutdown(void) {}
#endif
#if defined(ARC_NO_OPUS)
size_t  arc__opus_state_size(void) { return 16; }
bool    arc__opus_open(arc__opus *o, const uint8_t *d, size_t n) { (void)o; (void)d; (void)n; printf("ARC error this build plays no Opus (ARC_NO_OPUS)\n"); return false; }
void    arc__opus_rewind(arc__opus *o) { (void)o; }
int     arc__opus_read(arc__opus *o, float *pcm, int n) { (void)o; (void)pcm; (void)n; return -1; }
int     arc__opus_read_s16(arc__opus *o, int16_t *pcm, int n) { (void)o; (void)pcm; (void)n; return -1; }
int     arc__opus_channels(const arc__opus *o) { (void)o; return 1; }
int64_t arc__opus_length(const arc__opus *o) { (void)o; return 0; }
#endif
#if defined(ARC_NO_MP3)
size_t  arc__mp3_state_size(void) { return 16; }
bool    arc__mp3_open(arc__mp3 *m, const uint8_t *d, size_t n) { (void)m; (void)d;   /* (also asked about files that are no sound at all) */
    if (n > 3 && (!memcmp(d, "ID3", 3) || (d[0] == 0xFF && (d[1] & 0xE0) == 0xE0))) printf("ARC error this build plays no MP3 (ARC_NO_MP3)\n");
    return false; }
void    arc__mp3_rewind(arc__mp3 *m) { (void)m; }
int     arc__mp3_read(arc__mp3 *m, int16_t *out) { (void)m; (void)out; return -1; }
int     arc__mp3_channels(const arc__mp3 *m) { (void)m; return 1; }
int     arc__mp3_rate(const arc__mp3 *m) { (void)m; return 44100; }
int64_t arc__mp3_length(const arc__mp3 *m) { (void)m; return -1; }
#endif
