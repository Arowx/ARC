#!/usr/bin/env python3
"""An ARC game as an Android app: built, put on the phone and started (0.10.96, docs/ANDROID.md). No Gradle, no Java: the NDK's compiler and four tools of the SDK.

    build.bat android fps                          build it, install it on the phone that is plugged in, start it, show what it prints (Ctrl+C stops the showing)
    build.bat android samples\\demo\\demo.c --build  only build: build\\android\\demo.apk
    build.bat android fps --args "--fps"           started with the game's own flags
    build.bat android fps --release                for Google Play: a signed .aab with a version number of its own, an .apk to try or hand out, the store's pictures
    python tools/android_build.py --check          what is installed, what is missing, which phone is there

Needs Android Studio (or its command line tools) with "NDK (Side by side)" ticked in SDK Manager > SDK Tools, and a phone with USB debugging on.
A game may say more in its arc_game.json:  "android": { "package": "com.Arowx.mygame", "title": "My Game", "version": "1.2", "code": 12, "orientation": "portrait" }
The models' textures are packed in the phone's own format (ASTC: a quarter of the memory; tools/phone_textures.py, needs numpy and Pillow); "astc": false or --no-astc leaves them.
Its picture on the phone: icon.png beside the game or in its assets, square, best 512 pixels or more; without one it gets an arc in a colour of its own."""
import argparse, datetime, glob, hashlib, json, os, re, secrets, shlex, shutil, subprocess, sys, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import arcpng, phone_textures
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); WIN = os.name == 'nt'; EXE = '.exe' if WIN else ''
MIN_SDK = 26   # Android 8 (2017): AAudio
PLAY_SDK = 36   # what Google Play wants new apps and updates made for (since 31 August 2026)
COMPANY = "com.Arowx"   # a game without a "package" of its own is COMPANY.name. For good: Google Play never lets it change
KEYS = os.path.join(os.path.expanduser('~'), '.arc', 'android')   # the release key and the version numbers used: outside every repository


def inside(p): return os.path.normcase(p).startswith(os.path.normcase(ROOT + os.sep))
def number(name): return [int(x) for x in re.findall(r'\d+', os.path.basename(name))]
def newest(pattern, ok=lambda p: True): return max((p for p in glob.glob(pattern) if ok(p) and not re.search(r'rc|beta', p)), key=number, default=None)


class Tools:
    def __init__(self):
        e = os.environ.get; home = os.path.expanduser('~')
        self.sdk = next((p for p in (e('ANDROID_HOME'), e('ANDROID_SDK_ROOT'), os.path.join(e('LOCALAPPDATA', ''), 'Android', 'Sdk') if WIN else None, home + '/Android/Sdk', home + '/Library/Android/sdk', '/opt/android') if p and os.path.isdir(p)), None)
        s = self.sdk or ''; self.ndk = e('ANDROID_NDK_HOME') or (newest(s + '/ndk/*', lambda p: os.path.isdir(p + '/toolchains')) if s else None)
        self.bin = (glob.glob((self.ndk or '?') + '/toolchains/llvm/prebuilt/*/bin') or [None])[0]
        self.build = newest(s + '/build-tools/*', lambda p: os.path.exists(p + '/aapt2' + EXE)); self.platform = newest(s + '/platforms/android-*', lambda p: os.path.exists(p + '/android.jar'))
        self.adb = next((p for p in (s + '/platform-tools/adb' + EXE, shutil.which('adb')) if p and os.path.exists(p)), None)
        homes = [e('JAVA_HOME'), os.path.join(e('ProgramFiles', ''), 'Android', 'Android Studio', 'jbr') if WIN else None, os.path.join(e('LOCALAPPDATA', ''), 'Programs', 'Android Studio', 'jbr') if WIN else None, '/opt/android-studio/jbr', '/Applications/Android Studio.app/Contents/jbr/Contents/Home']
        self.java = next((h + '/bin/java' + EXE for h in homes if h and os.path.exists(h + '/bin/java' + EXE)), shutil.which('java')); k = os.path.join(os.path.dirname(self.java or ''), 'keytool' + EXE); self.keytool = k if self.java and os.path.exists(k) else shutil.which('keytool')

    def missing(self):
        m = []
        if not self.sdk: return ['the Android SDK: install Android Studio (https://developer.android.com/studio) and start it once, or set ANDROID_HOME']
        if not self.bin: m.append('the NDK: Android Studio > SDK Manager > SDK Tools > tick "NDK (Side by side)" > OK')
        if not self.build: m.append('the build tools: SDK Manager > SDK Tools > "Android SDK Build-Tools"')
        if not self.platform: m.append('an Android platform: SDK Manager > SDK Platforms > the newest one')
        if not self.java or not self.keytool: m.append('Java: it comes with Android Studio (its jbr folder); or set JAVA_HOME')
        return m


def run(cmd, what, **k):
    r = subprocess.run([str(c) for c in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace', **k)
    if r.returncode: sys.exit('%s\nARC error android: %s failed' % (r.stdout.strip()[-6000:], what))
    return r.stdout


def find_game(name):
    n = name.rstrip('/\\'); leaf = os.path.splitext(os.path.basename(n))[0]
    for p in (n, '%s/main.c' % n, '%s/%s.c' % (n, leaf), 'templates/%s/main.c' % n, 'samples/%s/%s.c' % (n, leaf)):
        for q in (p, os.path.join(ROOT, p)):
            if os.path.isfile(q): return os.path.abspath(q), leaf if leaf != 'main' else os.path.basename(os.path.dirname(os.path.abspath(q)))
    sys.exit('ARC error android: no game "%s" (a .c file, a folder with main.c, or the name of a template or sample)' % name)


def facts(src, name):
    """what the package has to say about the game: from arc_game.json, else from its own arc_app"""
    d = os.path.dirname(src); t = open(src, encoding='utf-8', errors='replace').read(); a = {}
    for up in (d, os.path.dirname(d)):
        p = os.path.join(up, 'arc_game.json')
        if os.path.exists(p): a = json.load(open(p, encoding='utf-8')).get('android', {}); break
    app = t[t.rfind('arc_main('):]; g = lambda k: re.search(r'\.%s\s*=\s*(\d+)' % k, app); w, h = g('width'), g('height'); title = re.search(r'\.title\s*=\s*"((?:[^"\\]|\\.)*)"', app)
    title = a.get('title') or (title[1] if title and title[1] != '{title}' else name[:1].upper() + name[1:]); tall = w and h and int(h[1]) > int(w[1]); slug = re.sub(r'\W+', '_', name.lower()).strip('_') or 'game'
    if slug[0].isdigit(): slug = 'g' + slug
    f = dict(package=a.get('package', COMPANY + '.' + slug), title=title, version=str(a.get('version', '1.0')), code=int(a.get('code', 1)), orientation=a.get('orientation') or ('portrait' if tall else 'landscape'), astc=a.get('astc', True))
    talks = a.get('microphone', bool(re.search(r'\barc_(mic|net_voice)_open\s*\(', ''.join(open(p, encoding='utf-8', errors='replace').read() for p in glob.glob(os.path.join(d, '*.[ch]'))))))   # the phone asks the player
    f['mic'] = '\n  <uses-permission android:name="android.permission.RECORD_AUDIO"/>\n  <uses-feature android:name="android.hardware.microphone" android:required="false"/>' if talks else ''
    if not re.fullmatch(r'[A-Za-z]\w*(\.[A-Za-z]\w*)+', f['package']): sys.exit('ARC error android: "%s" is not a package name (like com.Arowx.mygame)' % f['package'])
    return f


def compile_game(T, src, name, abis, out, extra):
    libs = {}
    cc = os.path.join(T.bin, 'clang' + EXE); glue = os.path.join(T.ndk, 'sources', 'android', 'native_app_glue')
    engine = max(os.path.getmtime(p) for d in ('src', 'include') for p in glob.glob(os.path.join(ROOT, d, '*')))
    for abi in abis:
        tri = {'arm64-v8a': 'aarch64', 'x86_64': 'x86_64', 'armeabi-v7a': 'armv7a'}[abi]; o = os.path.join(out, abi); os.makedirs(o, exist_ok=True)
        flags = ['--target=%s-linux-android%s%d' % (tri, 'eabi' if abi == 'armeabi-v7a' else '', MIN_SDK), '-std=c11', '-O2', '-g1', '-fPIC', '-ffp-contract=off', '-fvisibility=hidden', '-ffunction-sections', '-fdata-sections', '-D_GNU_SOURCE', '-w', '-I' + os.path.join(ROOT, 'include'), '-I' + glue,
                 '-DARC_ANDROID_NAME="%s"' % name] + extra
        key = hashlib.sha1((' '.join(flags) + T.ndk).encode()).hexdigest()[:10]; arc_o = os.path.join(o, 'arc_%s.o' % key); game_o = os.path.join(o, 'game.o')
        if not os.path.exists(arc_o) or os.path.getmtime(arc_o) < engine: print('compiling ARC for %s ...' % abi, flush=True); run([cc, *flags, '-c', os.path.join(ROOT, 'src', 'arc.c'), '-o', arc_o], 'compiling ARC')
        print('compiling %s ...' % os.path.relpath(src, ROOT) if inside(src) else 'compiling %s ...' % src, flush=True)
        run([cc, *flags, '-I' + os.path.dirname(src), '-c', src, '-o', game_o], 'compiling the game')
        lib = os.path.join(o, 'libmain.so'); full = os.path.join(o, 'libmain.full.so')
        run([cc, flags[0], '-shared', '-Wl,-soname,libmain.so', '-Wl,-z,max-page-size=16384', '-Wl,--gc-sections', '-Wl,--no-undefined', '-u', 'ANativeActivity_onCreate', '-static-libgcc', arc_o, game_o, '-o', full, '-landroid', '-llog', '-lEGL', '-lGLESv3', '-laaudio', '-lm', '-ldl'], 'linking')
        run([os.path.join(T.bin, 'llvm-strip' + EXE), '--strip-all', '-o', lib, full], 'stripping'); libs[abi] = lib
    return libs


MANIFEST = '''<?xml version="1.0" encoding="utf-8"?>
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="%(package)s" android:versionCode="%(code)d" android:versionName="%(version)s">
  <uses-sdk android:minSdkVersion="%(min)d" android:targetSdkVersion="%(target)d"/>
  <uses-feature android:glEsVersion="0x00030000" android:required="true"/>
  <uses-feature android:name="android.hardware.touchscreen" android:required="false"/>
  <uses-feature android:name="android.hardware.gamepad" android:required="false"/>
  <uses-permission android:name="android.permission.INTERNET"/>
  <uses-permission android:name="android.permission.VIBRATE"/>%(mic)s
  <application android:label="@string/title"%(icon)s android:hasCode="false" android:extractNativeLibs="false" android:appCategory="game" android:allowBackup="true" android:enableOnBackInvokedCallback="false" android:debuggable="%(debug)s" android:theme="@style/Game">
    <activity android:name="android.app.NativeActivity" android:exported="true" android:launchMode="singleTask" android:screenOrientation="%(orient)s" android:resizeableActivity="false" android:windowSoftInputMode="stateHidden|adjustNothing"
              android:configChanges="orientation|screenSize|smallestScreenSize|screenLayout|density|keyboard|keyboardHidden|navigation|touchscreen|uiMode|locale|layoutDirection|fontScale|colorMode">
      <meta-data android:name="android.app.lib_name" android:value="main"/>
      <intent-filter><action android:name="android.intent.action.MAIN"/><category android:name="android.intent.category.LAUNCHER"/></intent-filter>
    </activity>
  </application>
</manifest>
'''


def resources(T, src, name, f, st, debug):
    """res/ and the manifest: the title, the styles, the icon in both of Android's ways"""
    esc = lambda s: s.replace('&', '&amp;').replace('<', '&lt;').replace("'", "\\'").replace('"', '\\"')
    res = os.path.join(st, 'res'); d = os.path.dirname(src); own = next((p for p in (d + '/icon.png', d + '/assets/icon.png') if os.path.exists(p)), None)
    try: im = arcpng.read(own) if own else arcpng.default(name, 432)
    except (ValueError, KeyError) as e: sys.exit('ARC error android: the icon: %s' % e)
    if im[0] != im[1]: sys.exit('ARC error android: %s is %d x %d: an icon is square' % (own, im[0], im[1]))
    rgb, full = arcpng.rim(im); back = '#%02X%02X%02X' % rgb; key = hashlib.sha1((open(own, 'rb').read() if own else name.encode()) + b'1').hexdigest()[:12]; keep = os.path.join(os.path.dirname(st), 'icon_' + key); os.makedirs(keep, exist_ok=True)
    if not os.path.exists(keep + '/front.png'): arcpng.write(keep + '/icon.png', arcpng.resize(im, 192, 192)); arcpng.write(keep + '/front.png', arcpng.front(im))
    file = lambda p, t: (os.makedirs(os.path.dirname(os.path.join(res, p)), exist_ok=True), open(os.path.join(res, p), 'w', encoding='utf-8').write(t))
    cut = '<item name="android:windowLayoutInDisplayCutoutMode">%s</item>'; splash = cut % 'always' + '<item name="android:windowSplashScreenBackground">@color/icon_back</item>'
    for v, more in (('values', ''), ('values-v27', cut % 'shortEdges'), ('values-v30', cut % 'always'), ('values-v31', splash)):
        file(v + '/styles.xml', '<resources><style name="Game" parent="@android:style/Theme.NoTitleBar.Fullscreen"><item name="android:windowBackground">@android:color/black</item>%s</style></resources>' % more)
    file('values/title.xml', '<resources><string name="title">%s</string><color name="icon_back">%s</color></resources>' % (esc(f['title']), back))
    file('mipmap-anydpi-v26/icon.xml', '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android"><background android:drawable="@color/icon_back"/><foreground android:drawable="@mipmap/front"/></adaptive-icon>')
    os.makedirs(res + '/mipmap-xxxhdpi'); shutil.copy(keep + '/icon.png', res + '/mipmap-xxxhdpi/icon.png'); shutil.copy(keep + '/front.png', res + '/mipmap-xxxhdpi/front.png')
    man = os.path.join(st, 'AndroidManifest.xml'); open(man, 'w', encoding='utf-8').write(MANIFEST % dict(f, min=MIN_SDK, target=min(PLAY_SDK, number(T.platform)[0]), icon=' android:icon="@mipmap/icon"', debug='true' if debug else 'false', orient={'landscape': 'sensorLandscape', 'portrait': 'sensorPortrait', 'any': 'fullSensor'}.get(f['orientation'], f['orientation'])))
    flat = os.path.join(st, 'res.zip'); run([os.path.join(T.build, 'aapt2' + EXE), 'compile', '--dir', res, '-o', flat], 'aapt2 compile'); return man, flat, im, own


def link(T, man, flat, out, *more): run([os.path.join(T.build, 'aapt2' + EXE), 'link', '-I', os.path.join(T.platform, 'android.jar'), '--manifest', man, '-o', out, *more, flat], 'aapt2 link')


def phone_pack(src, f, st, top, keep):
    """a copy of the assets with the textures as phones want them -> the folder to pack"""
    if not f['astc'] or not any(n.lower().endswith(('.arcm', '.arct')) for _, _, ns in os.walk(os.path.join(top, 'assets')) for n in ns): return top
    if any(re.search(r'\barc_mesh_set_cutout\s*\(', open(p, encoding='utf-8', errors='replace').read()) for p in glob.glob(os.path.join(os.path.dirname(src), '*.[ch]'))):
        print('the textures stay as they are: arc_mesh_set_cutout needs to read them'); return top
    if not phone_textures.ready(): print('the textures stay as they are. With numpy and Pillow they take a quarter of the phone\'s memory:  "%s" -m pip install numpy pillow' % sys.executable); return top
    to = os.path.join(st, 'phone'); shutil.copytree(os.path.join(top, 'assets'), os.path.join(to, 'assets')); n, before, after = phone_textures.folder(os.path.join(to, 'assets'), keep)
    if n: print('textures of %d model%s: %.1f MB of the phone\'s memory instead of %.1f' % (n, '' if n == 1 else 's', after / 1e6, before / 1e6))
    return to


def pack_assets(src, st, f):
    d = os.path.dirname(src); pack = os.path.join(st, 'assets.arcpak'); top = next((q for q in (d, os.path.dirname(d)) if os.path.isdir(os.path.join(q, 'assets'))), None)
    if top: top = phone_pack(src, f, st, top, os.path.join(os.path.dirname(st), 'textures')); run([sys.executable, os.path.join(ROOT, 'tools', 'arcpak.py'), pack, 'assets'], 'packing the assets', cwd=top)
    return pack if top else None


def debug_key(T):
    key = os.path.join(os.path.expanduser('~'), '.android', 'debug.keystore')   # the one Android Studio uses for its own test builds
    if not os.path.exists(key): os.makedirs(os.path.dirname(key), exist_ok=True); run([T.keytool, '-genkeypair', '-keystore', key, '-storepass', 'android', '-keypass', 'android', '-alias', 'androiddebugkey', '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10950', '-dname', 'CN=Android Debug,O=Android,C=US'], 'making the test key')
    return key, 'androiddebugkey', 'android'


def release_key(T):
    """the key that says an update comes from the same people: made once, kept in the user's own folder, its password beside it. Neither is ever printed"""
    key, word = os.path.join(KEYS, 'upload.p12'), os.path.join(KEYS, 'upload-password.txt')
    if os.path.exists(key) != os.path.exists(word): sys.exit('ARC error android: %s and %s belong together, and one is missing: put it back from your backup' % (key, word))
    if not os.path.exists(key):
        os.makedirs(KEYS, exist_ok=True); w = secrets.token_urlsafe(24)
        fd = os.open(word, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, 'w') as h: h.write(w + '\n')
        try: run([T.keytool, '-genkeypair', '-keystore', key, '-storetype', 'PKCS12', '-storepass:env', 'ARC_KEY_WORD', '-alias', 'upload', '-keyalg', 'RSA', '-keysize', '4096', '-validity', '12000', '-dname', 'CN=%s' % COMPANY], 'making the release key', env=dict(os.environ, ARC_KEY_WORD=w))
        except SystemExit: os.remove(word); raise
        if not WIN: os.chmod(key, 0o600)
        print('\nmade your release key: %s\n  KEEP A COPY of that folder somewhere safe (not in a repository, not in a chat). Every update of every game is signed with it.\n' % KEYS, flush=True)
    return key, 'upload', open(word).read().strip()


def sign(T, key, unsigned, out, bundle=False):
    k, alias, word = key; how = ['--min-sdk-version', str(MIN_SDK), '--v1-signing-enabled', 'true', '--v2-signing-enabled', 'false', '--v3-signing-enabled', 'false', '--v4-signing-enabled', 'false'] if bundle else ['--v4-signing-enabled', 'false']
    run([T.java, '-jar', os.path.join(T.build, 'lib', 'apksigner.jar'), 'sign', '--ks', k, '--ks-pass', 'env:ARC_KEY_WORD', '--key-pass', 'env:ARC_KEY_WORD', '--ks-key-alias', alias, *how, '--out', out, unsigned], 'signing', env=dict(os.environ, ARC_KEY_WORD=word))


def make_apk(T, man, flat, libs, pack, st, key, apk):
    base = os.path.join(st, 'base.apk'); link(T, man, flat, base)
    with zipfile.ZipFile(base, 'a', zipfile.ZIP_STORED) as z:   # stored: the phone maps both straight from the package
        for abi, lib in libs.items(): z.write(lib, 'lib/%s/libmain.so' % abi)
        if pack: z.write(pack, 'assets/assets.arcpak')
    al = os.path.join(st, 'aligned.apk'); run([os.path.join(T.build, 'zipalign' + EXE), '-f', '-P', '16', '4', base, al], 'zipalign'); sign(T, key, al, apk)


def package(T, src, name, f, libs, out, apk):
    st = os.path.join(out, 'stage'); shutil.rmtree(st, ignore_errors=True); os.makedirs(st); man, flat, _, _ = resources(T, src, name, f, st, True)
    make_apk(T, man, flat, libs, pack_assets(src, st, f), st, debug_key(T), apk); shutil.rmtree(st, ignore_errors=True)


# ---- Google Play's format: a zip of the same things, with its lists as protocol buffers (few enough to write by hand; bundletool agrees with them) ----
def pb(n, v):   # field n: bytes or text, or a whole number
    def var(x):
        o = b''
        while x > 127: o += bytes([x & 127 | 128]); x >>= 7
        return o + bytes([x])
    if isinstance(v, int): return var(n << 3) + var(v)
    v = v.encode() if isinstance(v, str) else v; return var(n << 3 | 2) + var(len(v)) + v
ABI = {'armeabi-v7a': 2, 'arm64-v8a': 3, 'x86_64': 5}


def make_aab(T, man, flat, libs, pack, st, key, aab):
    proto = os.path.join(st, 'proto.apk'); link(T, man, flat, proto, '--proto-format'); raw = os.path.join(st, 'raw.aab'); objcopy = os.path.join(T.bin, 'llvm-objcopy' + EXE)
    config = pb(1, pb(2, '1.18.1')) + pb(2, pb(2, pb(1, 1) + pb(2, 2))) + pb(3, pb(1, 'assets/**.arcpak'))   # made for bundletool 1.18.1; libraries stored, on 16 KB pages; the pack stored
    with zipfile.ZipFile(raw, 'w', zipfile.ZIP_DEFLATED) as z, zipfile.ZipFile(proto) as p:
        z.writestr('BundleConfig.pb', config)
        for n in p.namelist(): z.writestr('base/' + ('manifest/' if n == 'AndroidManifest.xml' else '') + n, p.read(n))
        z.writestr('base/native.pb', b''.join(pb(1, pb(1, 'lib/' + abi) + pb(2, pb(1, pb(1, ABI[abi])))) for abi in libs))
        for abi, lib in libs.items():
            z.write(lib, 'base/lib/%s/libmain.so' % abi); sym = os.path.join(st, abi + '.dbg'); run([objcopy, '--only-keep-debug', lib[:-3] + '.full.so', sym], 'keeping the names for crash reports')
            z.write(sym, 'BUNDLE-METADATA/com.android.tools.build.debugsymbols/%s/libmain.so.dbg' % abi)
        if pack: z.write(pack, 'base/assets/assets.arcpak'); z.writestr('base/assets.pb', pb(1, pb(1, 'assets') + pb(2, b'')))
    signed = os.path.join(st, 'signed.aab'); sign(T, key, raw, signed, True)
    with zipfile.ZipFile(signed) as a, zipfile.ZipFile(aab, 'w', zipfile.ZIP_DEFLATED) as z:   # the signature first, as jarsigner has it
        for n in sorted(a.namelist(), key=lambda n: (n != 'META-INF/MANIFEST.MF', not n.startswith('META-INF/'))): z.writestr(n, a.read(n), a.getinfo(n).compress_type)


def next_code(f):
    """Google Play takes each version number once: more than any before"""
    p = os.path.join(KEYS, 'released.json'); r = json.load(open(p)) if os.path.exists(p) else {}; return max(f['code'], r.get(f['package'], {}).get('code', 0) + 1), p, r


def release(T, src, name, f, abis, out, extra):
    if number(T.platform)[0] < PLAY_SDK: sys.exit('ARC error android: Google Play wants apps made for Android %d: SDK Manager > SDK Platforms > tick it > OK' % (PLAY_SDK - 20))
    f['code'], book, was = next_code(f); key = release_key(T); libs = compile_game(T, src, name, abis, out, extra); st = os.path.join(out, 'stage'); shutil.rmtree(st, ignore_errors=True); os.makedirs(st)
    man, flat, im, own = resources(T, src, name, f, st, False); pack = pack_assets(src, st, f); to = os.path.join(out, 'release'); os.makedirs(to, exist_ok=True); aab = os.path.join(to, name + '.aab'); apk = os.path.join(to, name + '.apk')
    make_aab(T, man, flat, libs, pack, st, key, aab); make_apk(T, man, flat, libs, pack, st, key, apk); shutil.rmtree(st, ignore_errors=True)
    big = arcpng.resize(im, 512, 512); arcpng.write(os.path.join(to, name + '-icon-512.png'), big); rgb, _ = arcpng.rim(im); arcpng.write(os.path.join(to, name + '-feature-1024x500.png'), arcpng.lay(arcpng.plain(1024, 500, rgb), arcpng.resize(im, 360, 360), 332, 70))
    was[f['package']] = dict(code=f['code'], version=f['version'], date=str(datetime.date.today())); os.makedirs(KEYS, exist_ok=True); open(book, 'w').write(json.dumps(was, indent=1))
    mb = lambda p: '%.1f MB' % (os.path.getsize(p) / 1048576)
    print('released %s %s (version number %d), %s, in %s:\n  %s.aab  %s  for Google Play\n  %s.apk  %s  the same game to try, or to hand out yourself (itch.io)\n  %s-icon-512.png, %s-feature-1024x500.png  for the store page' % (f['title'], f['version'], f['code'], f['package'], os.path.relpath(to) if os.path.splitdrive(to)[0] == os.path.splitdrive(os.getcwd())[0] else to, name, mb(aab), name, mb(apk), name, name), flush=True)
    if not own: print('ARC warn android: %s has no icon.png beside it: it got a plain one' % name)
    if os.path.getsize(apk) > 190 << 20: print('ARC warn android: Google Play takes at most 200 MB')
    return apk


def phones(T):
    if not T.adb: return []
    r = subprocess.run([T.adb, 'devices', '-l'], capture_output=True, text=True).stdout.splitlines()[1:]; return [(l.split()[0], l.split()[1], (re.search(r'model:(\S+)', l) or [0, '?'])[1]) for l in r if len(l.split()) > 1]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('game', nargs='?', default='samples/demo/demo.c'); ap.add_argument('--build', action='store_true', help='only build'); ap.add_argument('--release', action='store_true', help='for Google Play; with --install also onto the phone'); ap.add_argument('--install', action='store_true')
    ap.add_argument('--args', default='', help="the game's flags"); ap.add_argument('--abi', default='arm64-v8a', help='arm64-v8a (every phone of today), x86_64 (emulators), or both with a comma'); ap.add_argument('--check', action='store_true')
    ap.add_argument('--device', help='which one, when several are plugged in'); ap.add_argument('--no-log', action='store_true'); ap.add_argument('--no-astc', action='store_true', help='pack the textures as they are'); ap.add_argument('--define', action='append', default=[], metavar='NAME[=X]'); a = ap.parse_args(); T = Tools(); bad = T.missing()
    if a.check:
        for k in ('sdk', 'ndk', 'build', 'platform', 'java', 'adb'): print('  %-9s %s' % (k, getattr(T, k) or 'not found'))
        for m in bad: print('missing: ' + m)
        for p in phones(T) or [('no phone', 'plug it in, unlock it, and allow USB debugging', '')]: print('  phone     %s %s %s' % p)
        sys.exit(1 if bad else 0)
    if bad: sys.exit('\n'.join('ARC error android: missing ' + m for m in bad))
    src, name = find_game(a.game); f = facts(src, name); f['astc'] = f['astc'] and not a.no_astc; out = os.path.join(ROOT if inside(src) else os.path.dirname(src), 'build', 'android'); os.makedirs(out, exist_ok=True); apk = os.path.join(out, name + '.apk')
    if a.release:
        apk = release(T, src, name, f, a.abi.split(','), out, ['-D' + x for x in a.define])
        if not a.install: return
    else: package(T, src, name, f, compile_game(T, src, name, a.abi.split(','), out, ['-D' + x for x in a.define]), out, apk); print('built %s (%.1f MB): %s, %s' % (os.path.relpath(apk) if os.path.splitdrive(apk)[0] == os.path.splitdrive(os.getcwd())[0] else apk, os.path.getsize(apk) / 1048576, f['title'], f['package']), flush=True)
    if a.build: return
    ph = [p for p in phones(T) if not a.device or p[0] == a.device]; ok = [p for p in ph if p[1] == 'device']
    if not T.adb: sys.exit('ARC error android: adb not found: SDK Manager > SDK Tools > "Android SDK Platform-Tools"')
    if not ok: sys.exit('no phone to put it on: ' + ('unlock it and tap Allow on "Allow USB debugging?", then run this again' if ph else 'plug it in, with USB debugging on (Settings > System > Developer options)'))
    if len(ok) > 1: sys.exit('several phones: choose one with --device ' + ' or '.join(p[0] for p in ok))
    adb = [T.adb, '-s', ok[0][0]]; print('installing on %s ...' % ok[0][2], flush=True); r = subprocess.run(adb + ['install', '-r', apk], capture_output=True, text=True); t = r.stdout + r.stderr
    if 'INSTALL_FAILED_UPDATE_INCOMPATIBLE' in t: sys.exit('ARC error android: an app called %s signed with another key is on the phone: remove it there first (its saves go with it), then run this again' % f['package'])
    if r.returncode or 'Success' not in t: sys.exit(t.strip() + '\nARC error android: installing failed')
    subprocess.run(adb + ['logcat', '-c'], capture_output=True); cmd = ['am', 'start', '-S', '-n', f['package'] + '/android.app.NativeActivity']
    if a.args: cmd += ['--es', 'args', shlex.quote(a.args)]
    run(adb + ['shell'] + cmd, 'starting it'); print('started %s on %s' % (f['title'], ok[0][2]), flush=True)
    if a.no_log: return
    print('what it prints (Ctrl+C to stop watching; the game goes on):', flush=True)
    try: subprocess.run(adb + ['logcat', '-v', 'raw', 'ARC:V', 'AndroidRuntime:E', 'DEBUG:F', 'libc:F', '*:S'])
    except KeyboardInterrupt: pass


if __name__ == '__main__': main()
