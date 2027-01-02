/* ARC unity build: compile this one file (plus your game) for any platform.
 *   Windows : cl /O2 game.c arc/src/arc.c            (Win32 + Direct3D 11)
 *   Linux   : cc -O2 game.c arc/src/arc.c -lX11 -lGL -lm -ldl
 *   Web     : emcc -O2 game.c arc/src/arc.c -sUSE_WEBGL2=1 ...   (see build.sh)
 *   Headless only (no window code at all): add -DARC_HEADLESS_ONLY
 */
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif
/* 0.9.7: no fused multiply-add anywhere in ARC (a*b + c rounded once instead of twice gives other bits): physics,
   navigation, terrain and arc_dmath must come out the same on every compiler. build.sh passes -ffp-contract=off for gcc;
   clang (and Emscripten) and MSVC are told here. */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize ("fp-contract=off")   /* gcc ignores the STDC pragma; its GNU mode (-std=gnu11) fuses on any FMA cpu */
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif
#if defined(ARC_LEAN)      /* 0.10.75: leave out what a web page rarely needs (arc_lean.c) */
#define ARC_NO_AGENT
#define ARC_NO_SOFT
#define ARC_NO_NET
#define ARC_NO_EDITOR
#define ARC_NO_OPUS
#define ARC_NO_MP3
#define ARC_NO_MIC
#endif
#if defined(ARC_NO_AGENT) || defined(ARC_NO_SOFT) || defined(ARC_NO_NET) || defined(ARC_NO_EDITOR) || defined(ARC_NO_OPUS) || defined(ARC_NO_MP3) || defined(ARC_NO_MIC)
#define ARC__LEFT_OUT
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#elif defined(_MSC_VER)
#pragma warning(disable : 4505)
#endif
#endif
#if defined(ARC_NO_AGENT)
enum { ARC__NO_AGENT = 1 };
#else
enum { ARC__NO_AGENT = 0 };
#endif
#include "arc_internal.h"
#include "arc_core.c"
#if !defined(ARC_NO_AGENT)
#include "arc_console.c"  /* 0.10.57 */
#endif
#include "arc_texc.c"
#include "arc_zstd.c"     /* 0.10.20 */
#include "arc_meshopt.c"  /* 0.10.23 */
#include "arc_gfx.c"
#include "arc_env.c"      /* 0.10.45 */
#include "arc_day.c"      /* 0.10.76 */
#include "arc_lightgrid.c" /* 0.10.46 */
#include "arc_shader.c"    /* 0.10.52 */
#include "arc_marker.c"
#include "arc_scene.c"
#include "arc_cutout.c"    /* 0.10.81 */
#include "arc_anim.c"
#include "arc_fx.c"
#include "arc_bill.c"
#include "arc_collide.c"
#include "arc_jobs.c"      /* 0.12.0 */
#include "arc_spatial.c"   /* 0.10.34 */
#include "arc_nav.c"
#include "arc_phys.c"
#include "arc_sea.c"       /* 0.10.82 */
#include "arc_terrain.c"
#include "arc_flow.c"   /* 0.10.35 */
#include "arc_ui.c"
#include "arc_touchpad.c"   /* 0.10.96 */
#include "arc_ux.c"
#include "arc_level.c"   /* 0.10.8 */
#if !defined(ARC_NO_EDITOR)
#include "arc_editor.c"
#endif
#include "arc_gif.c"
#include "arc_meshb.c"
#include "arc_jpeg.c"
#include "arc_font.c"
#if !defined(ARC_NO_SOFT)
#include "arc_soft.c"
#endif
#if !defined(ARC_NO_MP3)
#include "arc_mp3.c"
#else
static void mp3_init_tables(void) {}
#endif
#if !defined(ARC_NO_OPUS)
#include "arc_opus.c"     /* 0.10.24 */
#if !defined(ARC_NO_MIC)
#include "arc_speech.c"   /* 0.10.86 */
#else
static void sp_put_bit(op_ec *e, int val, unsigned logp) { (void)e; (void)val; (void)logp; }
#endif
#endif
#include "arc_audio.c"
#if !defined(ARC_NO_MIC)
#include "arc_mic.c"      /* 0.10.86 */
#endif
#include "arc_load.c"
#include "arc_webload.c"
#include "arc_turns.c"
#include "arc_board.c"
#include "arc_brain.c"     /* 0.10.0 */
#include "arc_senses.c"
#include "arc_shots.c"
#include "arc_rig.c"
#include "arc_weather.c"   /* 0.10.77 */
#include "arc_plant.c"     /* 0.10.78 */
#include "arc_land.c"      /* 0.10.79 */
#include "arc_river.c"     /* 0.10.82 */
#include "arc_wake.c"      /* 0.10.94 */
#include "arc_fauna.c"     /* 0.10.83 */
#include "arc_rts.c"     /* 0.10.36 */
#include "arc_scenefile.c" /* 0.10.89 */
#if !defined(ARC_NO_EDITOR)
#include "arc_sceneedit.c"
#endif
#include "arc_review.c"   /* 0.10.1 */
#include "arc_dmath.c"
#if !defined(ARC_NO_NET)
#include "arc_net.c"
#include "arc_rollback.c"
#if !defined(ARC_NO_MIC) && !defined(ARC_NO_OPUS)
#include "arc_seal.c"       /* 0.10.87 */
#endif
#include "arc_voicechat.c"
#endif
#if defined(ARC__LEFT_OUT)
#include "arc_lean.c"   /* 0.10.75 stand-ins for what is left out */
#endif

#if defined(ARC_HEADLESS_ONLY)
#if defined(__linux__)
#include <unistd.h>
#include <pthread.h>
#include "plat_threads.h"
#elif defined(_WIN32)   /* 0.12.1 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "plat_threads_win.h"
#endif
int main(int argc, char **argv) { return arc__run(argc, argv, &arc__platform_headless); }
#elif defined(__EMSCRIPTEN__)
#define ARC_GL 1
#define ARC_GLES 1
#include "arc_gl.c"
#include "plat_web.c"
#elif defined(__ANDROID__)   /* 0.10.96, docs/ANDROID.md */
#define ARC_GL 1
#define ARC_GLES 1
#include "arc_gl.c"
#include "plat_android.c"
#elif defined(_WIN32)
#define ARC_D3D11 1
#include "arc_d3d11.c"
#include "plat_win32.c"
#elif defined(__linux__)
#define ARC_GL 1
#include "arc_gl.c"
#include "plat_x11.c"
#else
#error "ARC: unsupported platform (build with -DARC_HEADLESS_ONLY for a headless-only binary)"
#endif
/* 0.12.0 threads for jobs: headless runs have them too (the loader and the light grids there stay on the main thread) */
const arc__threads *arc__job_threads(void) {
#if defined(__linux__)
    return &x_threads;
#elif defined(_WIN32)
    return &w_threads;
#else
    return NULL;
#endif
}
