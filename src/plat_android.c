/* ARC Android platform (0.10.96, docs/ANDROID.md): a NativeActivity, no Java of our own. EGL and OpenGL ES 3, touch, keys, AAudio, the game's assets as a pack inside
 * the app's package, saves in the app's folder, printf in logcat under the tag ARC. The game runs in a thread of its own (the NDK's android_native_app_glue); the
 * activity's callbacks come on the system's thread. Built by tools/android_build.py.
 * Tests and agents: adb shell am start -n PACKAGE/android.app.NativeActivity --es args "--cmd 'step 60; shot a.png'" (a relative name goes into the app's folder) */
#include "arc_internal.h"
#include <EGL/egl.h>
#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include <android/configuration.h>
#include <android/log.h>
#include <android/window.h>
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#define ANativeActivity_onCreate arc__glue_on_create   /* ours, below, goes first */
#include "android_native_app_glue.c"
#undef ANativeActivity_onCreate
#ifndef ARC_ANDROID_NAME
#define ARC_ANDROID_NAME "game"
#endif

static struct {
    struct android_app *app; EGLDisplay dpy; EGLConfig cfg; EGLContext ctx; EGLSurface surf; bool hidpi, resizable, awake, lost; int app_h; float sx, sy;   /* sx, sy: from the window's pixels to the game's */
    int ui[2]; volatile float cut[4]; volatile int kb_px, win_w, win_h; volatile bool insets_new; bool kb_on, kb_again, pads_seen; double next_look;   /* 0.11.0: jobs for the system's thread, and what it found */
    struct { int id; bool shakes; } pad[ARC_MAX_PADS];                                                           /* the gamepads, by slot: the device's number + 1 */
    AAudioStream *mic; int mic_state; double mic_asked; bool mic_lost, focus;
    int first; AAudioStream *au; char args[2048]; const char *argv[64]; int argc; AAsset *pack; volatile int quit;
} AD = { .first = -1 };

const char *arc__android_dir(void) { return AD.app->activity->internalDataPath; }
void *arc__gl_get_proc(const char *name) { return (void *)eglGetProcAddress(name); }
void arc__android_mount(void) {   /* the pack is stored uncompressed, so this is the package's own memory: no copy */
    if (AD.pack) return;
    AD.pack = AAssetManager_open(AD.app->activity->assetManager, "assets.arcpak", AASSET_MODE_BUFFER); if (!AD.pack) return;
    const void *d = AAsset_getBuffer(AD.pack); size_t n = (size_t)AAsset_getLength64(AD.pack); if (!d || n < 16) { arc_log("the package's assets cannot be read"); return; }
    uint8_t *own = (uint8_t *)(uintptr_t)d; if (memcmp(own, "ARCP", 4)) { arc_log("the package's assets are not an .arcpak"); return; }
    if (arc__pack_mount_owned(own, n, "assets.arcpak")) arc_log("assets: %d KB in the package", (int)(n >> 10));
}

/* ---- logcat ---- */
static void *log_thread(void *arg) {
    int fd = (int)(intptr_t)arg; char buf[2048]; size_t at = 0; ssize_t n;
    while ((n = read(fd, buf + at, sizeof buf - 1 - at)) > 0) {
        at += (size_t)n; buf[at] = 0; char *l = buf, *e;
        while ((e = strchr(l, '\n')) != NULL) { *e = 0; if (*l) __android_log_write(strstr(l, "ARC error") ? ANDROID_LOG_ERROR : strstr(l, "ARC warn") ? ANDROID_LOG_WARN : ANDROID_LOG_INFO, "ARC", l); l = e + 1; }
        at -= (size_t)(l - buf); memmove(buf, l, at + 1); if (at >= sizeof buf - 1) { __android_log_write(ANDROID_LOG_INFO, "ARC", buf); at = 0; }
    }
    return NULL;
}
static void log_start(void) {
    int fd[2]; pthread_t t; if (pipe(fd)) return;
    setvbuf(stdout, NULL, _IOLBF, 0); setvbuf(stderr, NULL, _IOLBF, 0); dup2(fd[1], 1); dup2(fd[1], 2); close(fd[1]);
    if (!pthread_create(&t, NULL, log_thread, (void *)(intptr_t)fd[0])) pthread_detach(t);
}

/* ---- the little that only Java can do ---- */
static JNIEnv *jni(void) { JNIEnv *e = NULL; JavaVM *vm = AD.app->activity->vm; if ((*vm)->GetEnv(vm, (void **)&e, JNI_VERSION_1_6) != JNI_OK) (*vm)->AttachCurrentThread(vm, &e, NULL); return e; }
static bool jni_bad(JNIEnv *e) { if (!(*e)->ExceptionCheck(e)) return false; (*e)->ExceptionClear(e); return true; }
static void full_screen(ANativeActivity *a) {   /* on the system's thread: no status bar and no navigation bar, they come back with a swipe and go again */
    JNIEnv *e = a->env; (*e)->PushLocalFrame(e, 16);
    jclass ac = (*e)->GetObjectClass(e, a->clazz); jobject win = (*e)->CallObjectMethod(e, a->clazz, (*e)->GetMethodID(e, ac, "getWindow", "()Landroid/view/Window;"));
    if (!jni_bad(e) && win) {
        jobject view = (*e)->CallObjectMethod(e, win, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, win), "getDecorView", "()Landroid/view/View;"));
        if (!jni_bad(e) && view) { (*e)->CallVoidMethod(e, view, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, view), "setSystemUiVisibility", "(I)V"), 0x1706); jni_bad(e); }   /* layout stable, behind both bars; both hidden; sticky */
    }
    (*e)->PopLocalFrame(e, NULL);
}
/* 0.11.0 jobs for the system's thread (its views may be touched from there only), one byte each through a pipe its looper watches */
static jobject decor_view(ANativeActivity *a, JNIEnv *e) {
    jobject win = (*e)->CallObjectMethod(e, a->clazz, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, a->clazz), "getWindow", "()Landroid/view/Window;")); if (jni_bad(e) || !win) return NULL;
    jobject v = (*e)->CallObjectMethod(e, win, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, win), "getDecorView", "()Landroid/view/View;")); return jni_bad(e) ? NULL : v;
}
static jobject service(ANativeActivity *a, JNIEnv *e, const char *name) {
    jobject s = (*e)->CallObjectMethod(e, a->clazz, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, a->clazz), "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;"), (*e)->NewStringUTF(e, name)); return jni_bad(e) ? NULL : s;
}
static void ui_keyboard(ANativeActivity *a, bool show) {
    JNIEnv *e = a->env; jobject v = decor_view(a, e), imm = v ? service(a, e, "input_method") : NULL; if (!imm) return;
    jclass ic = (*e)->GetObjectClass(e, imm), vc = (*e)->GetObjectClass(e, v);
    if (show) { (*e)->CallBooleanMethod(e, imm, (*e)->GetMethodID(e, ic, "showSoftInput", "(Landroid/view/View;I)Z"), v, 0); jni_bad(e); return; }
    jobject tok = (*e)->CallObjectMethod(e, v, (*e)->GetMethodID(e, vc, "getWindowToken", "()Landroid/os/IBinder;")); if (jni_bad(e) || !tok) return;
    (*e)->CallBooleanMethod(e, imm, (*e)->GetMethodID(e, ic, "hideSoftInputFromWindow", "(Landroid/os/IBinder;I)Z"), tok, 0); jni_bad(e); full_screen(a);
}
static int call_int(JNIEnv *e, jobject o, const char *m) { jmethodID id = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, o), m, "()I"); if (jni_bad(e) || !id) return 0; int v = (*e)->CallIntMethod(e, o, id); return jni_bad(e) ? 0 : v; }
static void ui_insets(ANativeActivity *a) {   /* the camera's notch, and how much the keyboard covers */
    JNIEnv *e = a->env; jobject v = decor_view(a, e), in, cut; if (!v) return;
    float c[4] = { 0, 0, 0, 0 }; int kb = 0; AD.win_w = call_int(e, v, "getWidth"); AD.win_h = call_int(e, v, "getHeight");
    in = (*e)->CallObjectMethod(e, v, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, v), "getRootWindowInsets", "()Landroid/view/WindowInsets;")); if (jni_bad(e) || !in) return;
    if (a->sdkVersion >= 28) {
        cut = (*e)->CallObjectMethod(e, in, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, in), "getDisplayCutout", "()Landroid/view/DisplayCutout;"));
        if (!jni_bad(e) && cut) { static const char *const M[4] = { "getSafeInsetLeft", "getSafeInsetTop", "getSafeInsetRight", "getSafeInsetBottom" }; for (int i = 0; i < 4; i++) c[i] = (float)call_int(e, cut, M[i]); }
    }
    if (a->sdkVersion >= 30) {   /* WindowInsets.Type.ime() is 8 */
        jobject r = (*e)->CallObjectMethod(e, in, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, in), "getInsets", "(I)Landroid/graphics/Insets;"), 8);
        if (!jni_bad(e) && r) { kb = (*e)->GetIntField(e, r, (*e)->GetFieldID(e, (*e)->GetObjectClass(e, r), "bottom", "I")); if (jni_bad(e)) kb = 0; }
    }
    if (kb * 4 > AD.win_h * 3) kb = AD.win_h * 55 / 100;   /* (some keyboards count the clear room above their keys) */
    for (int i = 0; i < 4; i++) AD.cut[i] = c[i];
    AD.kb_px = kb; AD.insets_new = true;
}
static void ui_ask_mic(ANativeActivity *a) {
    JNIEnv *e = a->env; jobjectArray w = (*e)->NewObjectArray(e, 1, (*e)->FindClass(e, "java/lang/String"), (*e)->NewStringUTF(e, "android.permission.RECORD_AUDIO"));
    (*e)->CallVoidMethod(e, a->clazz, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, a->clazz), "requestPermissions", "([Ljava/lang/String;I)V"), w, 1); jni_bad(e);
}
static int ui_job(int fd, int events, void *arg) {
    (void)events; ANativeActivity *a = (ANativeActivity *)arg; char b[64]; ssize_t n = read(fd, b, sizeof b);
    for (ssize_t i = 0; i < n; i++) { JNIEnv *e = a->env; (*e)->PushLocalFrame(e, 32); if (b[i] == 'K' || b[i] == 'k') ui_keyboard(a, b[i] == 'K'); else if (b[i] == 'I') ui_insets(a); else if (b[i] == 'M') ui_ask_mic(a); (*e)->PopLocalFrame(e, NULL); }
    return 1;
}
static void ui_do(char job) { if (AD.ui[1] > 0 && write(AD.ui[1], &job, 1) != 1) { } }
static void read_args(void) {   /* --es args "..." of `am start`: words, '...' or \"...\" keep spaces */
    JNIEnv *e = jni(); if (!e) return;
    (*e)->PushLocalFrame(e, 16); jobject act = AD.app->activity->clazz; jobject in = (*e)->CallObjectMethod(e, act, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, act), "getIntent", "()Landroid/content/Intent;"));
    if (!jni_bad(e) && in) {
        jstring s = (jstring)(*e)->CallObjectMethod(e, in, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, in), "getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;"), (*e)->NewStringUTF(e, "args"));
        if (!jni_bad(e) && s) { const char *c = (*e)->GetStringUTFChars(e, s, NULL); snprintf(AD.args, sizeof AD.args, "%s", c); (*e)->ReleaseStringUTFChars(e, s, c); }
    }
    (*e)->PopLocalFrame(e, NULL);
    char *p = AD.args; while (*p && AD.argc < 63) {
        while (*p == ' ') p++;
        if (!*p) break;
        char *w = p, *o = p, q = 0; AD.argv[AD.argc++] = w;
        for (; *p && (q || *p != ' '); p++) { if (q ? *p == q : *p == '\'' || *p == '"') q = q ? 0 : *p; else *o++ = *p; }
        if (*p) p++;
        *o = 0;
    }
}
static bool ad_open_url(const char *url) {
    JNIEnv *e = jni(); if (!e) return false;
    (*e)->PushLocalFrame(e, 16); jobject act = AD.app->activity->clazz; jclass uc = (*e)->FindClass(e, "android/net/Uri"), ic = (*e)->FindClass(e, "android/content/Intent"); bool ok = false;
    jobject u = (*e)->CallStaticObjectMethod(e, uc, (*e)->GetStaticMethodID(e, uc, "parse", "(Ljava/lang/String;)Landroid/net/Uri;"), (*e)->NewStringUTF(e, url));
    if (!jni_bad(e) && u) {
        jobject in = (*e)->NewObject(e, ic, (*e)->GetMethodID(e, ic, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V"), (*e)->NewStringUTF(e, "android.intent.action.VIEW"), u);
        if (!jni_bad(e) && in) { (*e)->CallVoidMethod(e, act, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, act), "startActivity", "(Landroid/content/Intent;)V"), in); ok = !jni_bad(e); }
    }
    (*e)->PopLocalFrame(e, NULL); return ok;
}

/* ---- sound ---- */
static aaudio_data_callback_result_t au_fill(AAudioStream *s, void *u, void *out, int32_t frames) { (void)s; (void)u; arc__audio_mix((float *)out, frames); return AAUDIO_CALLBACK_RESULT_CONTINUE; }
static void au_error(AAudioStream *s, void *u, aaudio_result_t r) { (void)s; (void)u; (void)r; AD.lost = true; }   /* headphones in or out: opened again in poll */
static void au_open(bool first) {
    AAudioStreamBuilder *b = NULL; int rate = 48000; if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) { if (first) arc__audio_init(rate); return; }
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT); AAudioStreamBuilder_setChannelCount(b, 2); AAudioStreamBuilder_setSampleRate(b, rate); AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(b, au_fill, NULL); AAudioStreamBuilder_setErrorCallback(b, au_error, NULL); aaudio_result_t r = AAudioStreamBuilder_openStream(b, &AD.au); AAudioStreamBuilder_delete(b);
    if (first) arc__audio_init(rate);
    if (r != AAUDIO_OK) { AD.au = NULL; arc_log("no sound: %s", AAudio_convertResultToText(r)); return; }
    int32_t burst = AAudioStream_getFramesPerBurst(AD.au); if (burst > 0) AAudioStream_setBufferSizeInFrames(AD.au, burst * 3);
    AAudioStream_requestStart(AD.au);
}
static void au_close(void) { if (AD.au) { AAudioStream_requestStop(AD.au); AAudioStream_close(AD.au); AD.au = NULL; } }

/* ---- 0.11.0 the microphone ---- */
static aaudio_data_callback_result_t mic_hear(AAudioStream *s, void *u, void *in, int32_t frames) { (void)s; (void)u; arc__mic_push((const float *)in, frames, 48000); return AAUDIO_CALLBACK_RESULT_CONTINUE; }
static void mic_error(AAudioStream *s, void *u, aaudio_result_t r) { (void)s; (void)u; (void)r; AD.mic_lost = true; }
static bool mic_allowed(void) {
    JNIEnv *e = jni(); if (!e) return false;
    (*e)->PushLocalFrame(e, 8); jobject act = AD.app->activity->clazz;
    int r = (*e)->CallIntMethod(e, act, (*e)->GetMethodID(e, (*e)->GetObjectClass(e, act), "checkSelfPermission", "(Ljava/lang/String;)I"), (*e)->NewStringUTF(e, "android.permission.RECORD_AUDIO")); bool ok = !jni_bad(e) && r == 0;
    (*e)->PopLocalFrame(e, NULL); return ok;
}
static void mic_close(void) { if (AD.mic) { AAudioStream_requestStop(AD.mic); AAudioStream_close(AD.mic); AD.mic = NULL; } AD.mic_lost = false; }
static int mic_start(void) {
    AAudioStreamBuilder *b = NULL; if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return ARC_MIC_NONE;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT); AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT); AAudioStreamBuilder_setChannelCount(b, 1); AAudioStreamBuilder_setSampleRate(b, 48000);
    void (*preset)(AAudioStreamBuilder *, int32_t); void *sym = dlsym(RTLD_DEFAULT, "AAudioStreamBuilder_setInputPreset"); memcpy(&preset, &sym, sizeof preset); if (sym) preset(b, 7);   /* Android 9 and later: VOICE_COMMUNICATION, with the phone's own echo and noise removal */
    AAudioStreamBuilder_setDataCallback(b, mic_hear, NULL); AAudioStreamBuilder_setErrorCallback(b, mic_error, NULL); aaudio_result_t r = AAudioStreamBuilder_openStream(b, &AD.mic); AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) { AD.mic = NULL; arc_log("no microphone: %s", AAudio_convertResultToText(r)); return ARC_MIC_NONE; }
    AAudioStream_requestStart(AD.mic); return ARC_MIC_READY;
}
static double ad_time(void);
static int ad_mic(int want) {   /* as arc__platform.mic */
    if (want == 1) {
        if (mic_allowed()) AD.mic_state = mic_start(); else { AD.mic_state = ARC_MIC_ASKING; AD.mic_asked = ad_time(); ui_do('M'); }
    } else if (want == 0) { mic_close(); AD.mic_state = ARC_MIC_OFF; }
    else if (AD.mic_state == ARC_MIC_ASKING && AD.awake && AD.focus && ad_time() - AD.mic_asked > 1) AD.mic_state = mic_allowed() ? mic_start() : ARC_MIC_DENIED;   /* (the question is a window of the system's, in front of us) */
    else if (AD.mic_lost) { mic_close(); AD.mic_state = mic_start(); }
    return AD.mic_state;
}

/* ---- 0.11.0 gamepads ---- */
static bool pad_there(int id) {   /* and does it still exist? */
    JNIEnv *e = jni(); if (!e) return true;
    (*e)->PushLocalFrame(e, 8); jclass dc = (*e)->FindClass(e, "android/view/InputDevice"); jobject d = (*e)->CallStaticObjectMethod(e, dc, (*e)->GetStaticMethodID(e, dc, "getDevice", "(I)Landroid/view/InputDevice;"), id);
    bool ok = !jni_bad(e) && d != NULL; (*e)->PopLocalFrame(e, NULL); return ok;
}
static int pad_slot(int id) {
    for (int s = 0; s < ARC_MAX_PADS; s++) if (AD.pad[s].id == id + 1) return s;
    arc__touch_pad_yield();   /* the on-screen one makes room */
    for (int s = 0; s < ARC_MAX_PADS; s++) if (!AD.pad[s].id) { AD.pad[s].id = id + 1; AD.pad[s].shakes = true; arc__input_pad_slot(s, true); printf("ARC log gamepad %d (device %d)\n", s, id); return s; }
    return -1;
}
static void pads_look(void) { for (int s = 0; s < ARC_MAX_PADS; s++) if (AD.pad[s].id && !pad_there(AD.pad[s].id - 1)) { AD.pad[s].id = 0; arc__input_pad_slot(s, false); printf("ARC log gamepad %d has gone\n", s); } }
static arc_key pad_button(int32_t k) {
    switch (k) {
    case AKEYCODE_BUTTON_A: case AKEYCODE_DPAD_CENTER: return ARC_PAD_A; case AKEYCODE_BUTTON_B: return ARC_PAD_B; case AKEYCODE_BUTTON_X: return ARC_PAD_X; case AKEYCODE_BUTTON_Y: return ARC_PAD_Y;
    case AKEYCODE_BUTTON_L1: return ARC_PAD_LB; case AKEYCODE_BUTTON_R1: return ARC_PAD_RB; case AKEYCODE_BUTTON_L2: return ARC_PAD_LT; case AKEYCODE_BUTTON_R2: return ARC_PAD_RT;
    case AKEYCODE_BUTTON_THUMBL: return ARC_PAD_LSTICK; case AKEYCODE_BUTTON_THUMBR: return ARC_PAD_RSTICK; case AKEYCODE_BUTTON_START: return ARC_PAD_START; case AKEYCODE_BUTTON_SELECT: return ARC_PAD_BACK; case AKEYCODE_BUTTON_MODE: return ARC_PAD_GUIDE;
    case AKEYCODE_DPAD_UP: return ARC_PAD_UP; case AKEYCODE_DPAD_DOWN: return ARC_PAD_DOWN; case AKEYCODE_DPAD_LEFT: return ARC_PAD_LEFT; case AKEYCODE_DPAD_RIGHT: return ARC_PAD_RIGHT;
    default: return ARC_KEY_NONE;
    }
}
static bool is_pad(int32_t src) { return (src & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK; }
static void pad_sticks(const AInputEvent *e) {
    int s = pad_slot(AInputEvent_getDeviceId(e)); if (s < 0) return;
    static const struct { int32_t from; arc_axis to; } M[4] = { { AMOTION_EVENT_AXIS_X, ARC_AXIS_LX }, { AMOTION_EVENT_AXIS_Y, ARC_AXIS_LY }, { AMOTION_EVENT_AXIS_Z, ARC_AXIS_RX }, { AMOTION_EVENT_AXIS_RZ, ARC_AXIS_RY } };
    for (int i = 0; i < 4; i++) { float v = AMotionEvent_getAxisValue(e, M[i].from, 0); arc__input_pad_axis(s, M[i].to, fabsf(v) < 0.08f ? 0 : v); }
    float lt = arc_maxf(AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_LTRIGGER, 0), AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_BRAKE, 0)), rt = arc_maxf(AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_RTRIGGER, 0), AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_GAS, 0));
    arc__input_pad_axis(s, ARC_AXIS_LT, lt); arc__input_pad_button(s, ARC_PAD_LT, lt > 0.5f); arc__input_pad_axis(s, ARC_AXIS_RT, rt); arc__input_pad_button(s, ARC_PAD_RT, rt > 0.5f);
    float hx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_X, 0), hy = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_Y, 0);
    arc__input_pad_button(s, ARC_PAD_LEFT, hx < -0.5f); arc__input_pad_button(s, ARC_PAD_RIGHT, hx > 0.5f); arc__input_pad_button(s, ARC_PAD_UP, hy < -0.5f); arc__input_pad_button(s, ARC_PAD_DOWN, hy > 0.5f);
}
/* the pad's own motor; for the on-screen pad the phone's. Called when the strength changes and every 0.4 s while it lasts */
static void ad_rumble(int s, float low, float high) {
    if (s < 0 || s >= ARC_MAX_PADS || (AD.pad[s].id && !AD.pad[s].shakes) || (!AD.pad[s].id && !(s == 0 && arc__touch_pad_feeding()))) return;
    JNIEnv *e = jni(); if (!e) return;
    (*e)->PushLocalFrame(e, 16); jobject v = NULL;
    if (AD.pad[s].id) {
        jclass dc = (*e)->FindClass(e, "android/view/InputDevice"); jobject d = (*e)->CallStaticObjectMethod(e, dc, (*e)->GetStaticMethodID(e, dc, "getDevice", "(I)Landroid/view/InputDevice;"), AD.pad[s].id - 1);
        if (!jni_bad(e) && d) { v = (*e)->CallObjectMethod(e, d, (*e)->GetMethodID(e, dc, "getVibrator", "()Landroid/os/Vibrator;")); if (jni_bad(e)) v = NULL; }
    } else v = service(AD.app->activity, e, "vibrator");
    jclass vc = v ? (*e)->GetObjectClass(e, v) : NULL; bool ok = v && (*e)->CallBooleanMethod(e, v, (*e)->GetMethodID(e, vc, "hasVibrator", "()Z")); if (jni_bad(e)) ok = false;
    if (!ok) { if (AD.pad[s].id) AD.pad[s].shakes = false; (*e)->PopLocalFrame(e, NULL); return; }
    int amp = arc_clampi((int)((low * 0.75f + high * 0.45f) * 255), 0, 255);
    if (amp < 12) (*e)->CallVoidMethod(e, v, (*e)->GetMethodID(e, vc, "cancel", "()V"));
    else {
        jclass fc = (*e)->FindClass(e, "android/os/VibrationEffect"); jobject f = (*e)->CallStaticObjectMethod(e, fc, (*e)->GetStaticMethodID(e, fc, "createOneShot", "(JI)Landroid/os/VibrationEffect;"), (jlong)500, (jint)amp);
        if (!jni_bad(e) && f) (*e)->CallVoidMethod(e, v, (*e)->GetMethodID(e, vc, "vibrate", "(Landroid/os/VibrationEffect;)V"), f);
    }
    jni_bad(e); (*e)->PopLocalFrame(e, NULL);
}

/* ---- the window ---- */
/* A game that asks for .hidpi gets every pixel, and arc_dpi_scale() says how many there are to a point; any other game gets as many lines as its own window has (720), as wide
   as this screen's shape makes that, and the screen's hardware scales it up. --lines N: another number of lines */
static void window_fit(void) {
    ANativeWindow *win = AD.app->window; ANativeWindow_setBuffersGeometry(win, 0, 0, 0); int nw = ANativeWindow_getWidth(win), nh = ANativeWindow_getHeight(win), w = nw, h = nh; if (nw < 1 || nh < 1) return;
    const char *v = arc_arg_value("lines"); int side = arc_mini(nw, nh), lines = v ? atoi(v) : AD.hidpi ? 0 : AD.app_h;
    if (lines >= 120 && lines < side) { w = (int)((int64_t)nw * lines / side + 4) & ~7; h = (int)((int64_t)nh * lines / side + 4) & ~7; ANativeWindow_setBuffersGeometry(win, w, h, 0); }
    AD.sx = (float)w / (float)nw; AD.sy = (float)h / (float)nh; int d = AConfiguration_getDensity(AD.app->config);
    arc__dpi = AD.hidpi && d >= 120 && d < 1000 ? (float)d / 160 * AD.sx : 1; arc__set_size(w, h);
}
static bool surface_make(void) {
    EGLint fmt = 0; eglGetConfigAttrib(AD.dpy, AD.cfg, EGL_NATIVE_VISUAL_ID, &fmt); window_fit(); ANativeWindow_setBuffersGeometry(AD.app->window, AD.sx < 1 ? arc_width() : 0, AD.sx < 1 ? arc_height() : 0, fmt);
    AD.surf = eglCreateWindowSurface(AD.dpy, AD.cfg, AD.app->window, NULL); if (AD.surf == EGL_NO_SURFACE) return false;
    if (!eglMakeCurrent(AD.dpy, AD.surf, AD.surf, AD.ctx)) { printf("ARC error EGL 0x%x: the picture is lost\n", (unsigned)eglGetError()); return false; }
    eglSwapInterval(AD.dpy, arc__vsync_on ? 1 : 0); return true;
}
static void surface_drop(void) { if (AD.surf == EGL_NO_SURFACE) return; eglMakeCurrent(AD.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); eglDestroySurface(AD.dpy, AD.surf); AD.surf = EGL_NO_SURFACE; }
static void on_cmd(struct android_app *app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW: if (AD.ctx != EGL_NO_CONTEXT && app->window && !surface_make()) AD.quit = 1; break;
    case APP_CMD_TERM_WINDOW: surface_drop(); break;
    case APP_CMD_WINDOW_RESIZED: case APP_CMD_CONFIG_CHANGED: if (AD.surf != EGL_NO_SURFACE && app->window) { surface_drop(); if (!surface_make()) AD.quit = 1; } break;
    case APP_CMD_RESUME: AD.awake = true; if (AD.au) AAudioStream_requestStart(AD.au); if (AD.mic) AAudioStream_requestStart(AD.mic); break;
    case APP_CMD_PAUSE: AD.awake = false; if (AD.au) AAudioStream_requestPause(AD.au); if (AD.mic) AAudioStream_requestStop(AD.mic); arc__input_clear(); arc__touch_pad_clear(); AD.first = -1; break;
    case APP_CMD_GAINED_FOCUS: AD.focus = true; AD.kb_on = false; AD.next_look = 0; arc__input_focus(true); break;
    case APP_CMD_LOST_FOCUS: AD.focus = false; arc__input_clear(); arc__input_focus(false); arc__touch_pad_clear(); AD.first = -1; break;
    default: break;
    }
}

/* ---- fingers and keys ---- */
/* 0.11.0 what a key types: from the system's own tables. (Android's keyboards send most letters as keys to a window like ours; what is on no key, such as emoji, does not come) */
static uint32_t key_char(const AInputEvent *ev) {
    JNIEnv *e = jni(); if (!e) return 0;
    (*e)->PushLocalFrame(e, 8); jclass kc = (*e)->FindClass(e, "android/view/KeyEvent");
    jobject k = (*e)->NewObject(e, kc, (*e)->GetMethodID(e, kc, "<init>", "(JJIIIIII)V"), (jlong)0, (jlong)0, 0, AKeyEvent_getKeyCode(ev), 0, AKeyEvent_getMetaState(ev), AInputEvent_getDeviceId(ev), AKeyEvent_getScanCode(ev)); int c = 0;
    if (!jni_bad(e) && k) { c = (*e)->CallIntMethod(e, k, (*e)->GetMethodID(e, kc, "getUnicodeChar", "(I)I"), AKeyEvent_getMetaState(ev)); if (jni_bad(e)) c = 0; }
    (*e)->PopLocalFrame(e, NULL); return c > 0 ? (uint32_t)c : 0;   /* (negative: an accent that waits for its letter) */
}
static arc_key map_key(int32_t k) {
    if (k >= AKEYCODE_A && k <= AKEYCODE_Z) return (arc_key)('A' + k - AKEYCODE_A);
    if (k >= AKEYCODE_0 && k <= AKEYCODE_9) return (arc_key)('0' + k - AKEYCODE_0);
    switch (k) {
    case AKEYCODE_BACK: case AKEYCODE_ESCAPE: return ARC_KEY_ESCAPE; case AKEYCODE_SPACE: return ARC_KEY_SPACE; case AKEYCODE_ENTER: return ARC_KEY_ENTER; case AKEYCODE_TAB: return ARC_KEY_TAB;
    case AKEYCODE_DEL: return ARC_KEY_BACKSPACE; case AKEYCODE_FORWARD_DEL: return ARC_KEY_DELETE; case AKEYCODE_DPAD_LEFT: return ARC_KEY_LEFT; case AKEYCODE_DPAD_RIGHT: return ARC_KEY_RIGHT;
    case AKEYCODE_DPAD_UP: return ARC_KEY_UP; case AKEYCODE_DPAD_DOWN: return ARC_KEY_DOWN; case AKEYCODE_SHIFT_LEFT: case AKEYCODE_SHIFT_RIGHT: return ARC_KEY_SHIFT;
    case AKEYCODE_CTRL_LEFT: case AKEYCODE_CTRL_RIGHT: return ARC_KEY_CTRL; case AKEYCODE_ALT_LEFT: case AKEYCODE_ALT_RIGHT: return ARC_KEY_ALT; case AKEYCODE_COMMA: return ARC_KEY_COMMA; case AKEYCODE_PERIOD: return ARC_KEY_PERIOD;
    default: return ARC_KEY_NONE;
    }
}
static void finger(const AInputEvent *e, size_t i, int phase) {
    int id = AMotionEvent_getPointerId(e, i); float x = AMotionEvent_getX(e, i) * AD.sx, y = AMotionEvent_getY(e, i) * AD.sy; if (arc__touch_pad_finger(id, phase, x, y)) return;
    if (phase == 2 && AD.kb_on) AD.kb_again = true;   /* (a tap in a field whose keyboard was put away brings it back) */
    arc__input_touch(id, phase, x, y);
    if (phase == 0 && AD.first < 0) { AD.first = id; arc__input_touch_mode(true); arc__input_mouse(x, y); arc__input_key(ARC_MOUSE_LEFT, true); }   /* the first finger is also the mouse */
    else if (id == AD.first) { arc__input_mouse(x, y); if (phase == 2) { arc__input_key(ARC_MOUSE_LEFT, false); AD.first = -1; } }
}
static int32_t on_input(struct android_app *app, AInputEvent *e) {
    (void)app;
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        int a = AKeyEvent_getAction(e);
        if (is_pad(AInputEvent_getSource(e))) { arc_key b = pad_button(AKeyEvent_getKeyCode(e)); if (b) { int s = pad_slot(AInputEvent_getDeviceId(e)); if (s >= 0 && a != AKEY_EVENT_ACTION_MULTIPLE) arc__input_pad_button(s, b, a == AKEY_EVENT_ACTION_DOWN); return 1; } }
        uint32_t c = a == AKEY_EVENT_ACTION_DOWN && !(AKeyEvent_getMetaState(e) & AMETA_CTRL_ON) ? key_char(e) : 0; if (c) arc__input_char(c);
        arc_key k = map_key(AKeyEvent_getKeyCode(e)); if (!k) return c ? 1 : 0;   /* volume and the like stay the phone's */
 if (a == AKEY_EVENT_ACTION_DOWN) arc__input_key(k, true); else if (a == AKEY_EVENT_ACTION_UP) arc__input_key(k, false);
        return 1;
    }
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_MOTION && is_pad(AInputEvent_getSource(e))) { pad_sticks(e); return 1; }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION || !(AInputEvent_getSource(e) & AINPUT_SOURCE_CLASS_POINTER)) return 0;
    int32_t a = AMotionEvent_getAction(e); size_t n = AMotionEvent_getPointerCount(e), at = (size_t)((a & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    switch (a & AMOTION_EVENT_ACTION_MASK) {
    case AMOTION_EVENT_ACTION_DOWN: case AMOTION_EVENT_ACTION_POINTER_DOWN: finger(e, at, 0); break;
    case AMOTION_EVENT_ACTION_MOVE: for (size_t i = 0; i < n; i++) finger(e, i, 1); break;
    case AMOTION_EVENT_ACTION_UP: case AMOTION_EVENT_ACTION_POINTER_UP: finger(e, at, 2); break;
    case AMOTION_EVENT_ACTION_CANCEL: for (size_t i = 0; i < n; i++) finger(e, i, 2); break;
    default: break;
    }
    return 1;
}

/* ---- the platform ---- */
static void pump(int wait_ms) {
    struct android_poll_source *src = NULL; int r;
    while ((r = ALooper_pollOnce(wait_ms, NULL, NULL, (void **)&src)) >= 0 || r == ALOOPER_POLL_CALLBACK) { if (r >= 0 && src) src->process(AD.app, src); if (AD.app->destroyRequested) { AD.quit = 1; return; } wait_ms = 0; src = NULL; }
}
static void ad_poll(void) {
    pump(0);
    if ((!AD.awake || AD.surf == EGL_NO_SURFACE) && !AD.quit) {   /* another app is in front: nothing runs, nothing plays */
        printf("ARC log away\n"); while ((!AD.awake || AD.surf == EGL_NO_SURFACE) && !AD.quit) pump(-1);
        if (!AD.quit) printf("ARC log back\n");
    }
    double now = ad_time(); if (now >= AD.next_look) { AD.next_look = now + (AD.kb_on ? 0.2 : 1.0); ui_do('I'); pads_look(); }   /* (turning the phone round moves the notch, and nobody says so) */
    if (AD.insets_new && !arc_arg_value("safe-area")) {
        AD.insets_new = false; for (int i = 0; i < 4; i++) arc__safe_insets[i] = AD.cut[i] * (i & 1 ? AD.sy : AD.sx);
        float kb = AD.kb_on ? AD.kb_px > 0 ? (float)AD.kb_px * AD.sy : AD.app->activity->sdkVersion < 30 ? (float)arc_height() * (arc_width() > arc_height() ? 0.55f : 0.42f) : 0 : 0; arc__ui_keyboard_px = kb;
    }
    bool typing = arc__ui_typing(); if (typing != AD.kb_on) { AD.kb_on = typing; ui_do(typing ? 'K' : 'k'); AD.next_look = now + 0.3; if (!typing) arc__ui_keyboard_px = 0; } else if (typing && AD.kb_again) ui_do('K');
    AD.kb_again = false;
    if (AD.lost) { AD.lost = false; au_close(); au_open(false); }
    if (AD.quit) arc_quit();
}
static bool ad_init(const arc_app *app, int w, int h) {
    (void)w; AD.hidpi = app->hidpi; AD.resizable = app->resizable; AD.app_h = arc_mini(w, h); if (AD.app_h < 240) AD.app_h = 720;
    AD.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY); if (!eglInitialize(AD.dpy, NULL, NULL)) { printf("ARC error EGL does not start\n"); return false; }
    int ms = arc__msaa >= 2 && arc__depth_mode == ARC_DEPTH_STANDARD ? arc__msaa >= 4 ? 4 : 2 : 0; EGLint n = 0;
    for (; ; ms = 0) {   /* without anti-aliasing when that is not to be had */
        const EGLint at[] = { EGL_RENDERABLE_TYPE, 0x40 /* ES 3 */, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_SAMPLE_BUFFERS, ms ? 1 : 0, EGL_SAMPLES, ms, EGL_NONE };
        if (eglChooseConfig(AD.dpy, at, &AD.cfg, 1, &n) && n > 0) break;
        if (!ms) { printf("ARC error no OpenGL ES 3 on this device\n"); return false; }
    }
    static const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE }; AD.ctx = eglCreateContext(AD.dpy, AD.cfg, EGL_NO_CONTEXT, ca);
    if (AD.ctx == EGL_NO_CONTEXT || !surface_make()) { printf("ARC error OpenGL ES 3 does not start (EGL 0x%x)\n", (unsigned)eglGetError()); return false; }
    printf("ARC log %s, %s, screen %dx%d at %d dpi, drawn %dx%d\n", (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION), (int)((float)arc_width() / AD.sx + 0.5f), (int)((float)arc_height() / AD.sy + 0.5f), AConfiguration_getDensity(AD.app->config), arc_width(), arc_height());
    if (arc_arg_flag("mute")) arc__audio_init(48000); else au_open(true);
    return arc__gfx_init(&arc__backend_gl, arc_width(), arc_height());
}
static void ad_present(void) {
    if (AD.surf != EGL_NO_SURFACE && !eglSwapBuffers(AD.dpy, AD.surf)) { EGLint e = eglGetError(); if (e == EGL_CONTEXT_LOST) { printf("ARC error the graphics driver took the picture away: start the game again\n"); AD.quit = 1; } }
}
static void ad_shutdown(void) { mic_close(); au_close(); surface_drop(); if (AD.ctx != EGL_NO_CONTEXT) eglDestroyContext(AD.dpy, AD.ctx); AD.ctx = EGL_NO_CONTEXT; }
static double ad_time(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9; }
static void ad_sleep(double s) { if (s > 0) usleep((useconds_t)(s * 1e6)); }
static bool ad_fullscreen(void) { return true; }
static void ad_set_vsync(bool on) { if (AD.surf != EGL_NO_SURFACE) eglSwapInterval(AD.dpy, on ? 1 : 0); }
#include "plat_threads.h"
static const arc__platform plat_android = { "android", ad_init, ad_poll, ad_present, ad_shutdown, ad_time, ad_sleep, NULL, NULL, ad_fullscreen, NULL, NULL, NULL,   /* saves: files, in the app's folder */
                                            NULL, NULL, &x_threads, NULL, NULL, NULL, NULL, NULL, NULL, ad_set_vsync, ad_rumble, ad_open_url, ad_mic };

/* ---- starting ---- */
static void (*glue_focus)(ANativeActivity *, int);
static void on_focus(ANativeActivity *a, int focus) { if (focus) full_screen(a); if (glue_focus) glue_focus(a, focus); }
__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *a, void *saved, size_t size) {
    ANativeActivity_setWindowFlags(a, AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
    if (!pipe(AD.ui)) ALooper_addFd(ALooper_forThread(), AD.ui[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, ui_job, a);
    arc__glue_on_create(a, saved, size); glue_focus = a->callbacks->onWindowFocusChanged; a->callbacks->onWindowFocusChanged = on_focus;
}
void android_main(struct android_app *app) {
    AD.app = app; app->onAppCmd = on_cmd; app->onInputEvent = on_input; AD.dpy = EGL_NO_DISPLAY; AD.ctx = EGL_NO_CONTEXT; AD.surf = EGL_NO_SURFACE;
    log_start(); setenv("XDG_DATA_HOME", app->activity->internalDataPath, 1); setenv("HOME", app->activity->internalDataPath, 1); if (chdir(app->activity->internalDataPath)) { }   /* saves and what games write */
    AD.argv[AD.argc++] = ARC_ANDROID_NAME; read_args(); while (!app->window && !AD.quit) pump(-1);
    if (!AD.quit) arc__run(AD.argc, (char **)(uintptr_t)AD.argv, &plat_android);
    fflush(stdout); usleep(50000); ANativeActivity_finish(app->activity); exit(0);   /* a new start begins with a new process: nothing left over from this one */
}
