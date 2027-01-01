#!/usr/bin/env sh
# ARC build script (Linux / WSL / macOS shell). No CMake, no libraries: one compiler call per target.
#   ./build.sh linux    [game.c] [out]   X11 + OpenGL 3.3            -> build/<name>
#   ./build.sh fps [args]                builds that template or sample and starts it (0.10.56): ./build.sh fps fps on
#                                        words are a command for the game, -- flags are its flags; ARC_NO_LAUNCH=1 only builds
#   ./build.sh headless [game.c] [out]   no window code at all        -> build/<name>_headless
#   ./build.sh win      [game.c] [out]   MinGW cross-compile, D3D11   -> build/<name>.exe
#   ./build.sh web      [game.c] [out]   Emscripten, WebGL2           -> build/web/<name>.html, then offers to serve it
#   ./build.sh web-small [game.c] [out]  the same, about a fifth less code to download; a little slower to run (0.10.74, docs/WEB.md)
#   ./build.sh web-lean [game.c] [out]   web-small without the parts of ARC the game does not use: up to half the code (0.10.75, docs/WEB.md)
#   ./build.sh serve    [game.c]         serve build/web and open <name>.html in the browser (tools/web_serve.py)
#                                        WEB_PACKS="levels music" (or "*"): those folders of assets/ become packs
#                                        fetched on demand (tools/web_packs.py, docs/WEB.md); WEB_CACHE=1: keep the
#                                        preloaded package in IndexedDB (on with WEB_PACKS)
#   ./build.sh hot      [game.c]         hot reload: build/arc_host (the engine) + build/libgame.so (the game; run
#                                        this again after editing and the running host loads the new code)
#   ./build.sh hot-headless [game.c]     the same with a headless host (agents)
#   ./build.sh test [-j N] [--only WORDS] [--list]   all of ARC's tests, on every core (tools/run_tests.py)
#   ./build.sh bench [--quick] [--only aa,light] [--list]   the benchmark (tools/bench.py); results in bench/results
#   ./build.sh relay                     arc_relay, the online host (0.8.5): build/arc_relay (+ build/arc_relay.exe with MinGW)
#   ./build.sh all                       every target for the sample game
# Default game: samples/demo/demo.c. Set DEBUG=1 for -O0 -g with sanitizers (linux/headless).
set -e
cd "$(dirname "$0")"
target=${1:-linux}
game=${2:-samples/demo/demo.c}
if [ -z "$2" ] && { [ "$target" = hot ] || [ "$target" = hot-headless ]; }; then game=samples/hot/hot.c; fi
name=${3:-$(basename -- "$game" .c)}
mkdir -p build
# 0.10.19: after a web build, offer to serve it and open the browser (a terminal only; No after 15 s; ARC_NO_LAUNCH=1 never)
serve_now() { if command -v python3 >/dev/null 2>&1; then python3 tools/web_serve.py "$1" --open "$2"; else python tools/web_serve.py "$1" --open "$2"; fi; }
serve_prompt() {
  if [ -n "$ARC_NO_LAUNCH" ] || [ ! -t 0 ] || [ ! -t 1 ]; then echo "serve it: ./build.sh serve $game  (or python3 tools/web_serve.py $1 --open $2)"; return 0; fi
  printf 'Serve %s and open %s in the browser now? [y/N] ' "$1" "$2"; ans=""
  read -t 15 ans 2>/dev/null || read ans || true; echo
  case "$ans" in y|Y|yes|YES) serve_now "$1" "$2" ;; *) echo "serve it later: ./build.sh serve $game" ;; esac
}
CFLAGS="-std=c11 -Wall -Wextra -O2 -ffp-contract=off -Iinclude"   # no fused multiply-adds: the same maths everywhere
[ -n "$DEBUG" ] && CFLAGS="-std=c11 -Wall -Wextra -O0 -g -ffp-contract=off -fsanitize=address,undefined -Iinclude"
[ "$1" = fuzz ] && { shift; exec python3 tools/fuzz.py "$@"; }   # 0.10.99: look for crashes with damaged files and messages (Linux, clang)
[ "$1" = android ] && { shift; exec python3 tools/android_build.py "$@"; }   # 0.10.96, docs/ANDROID.md
case "$target" in
  linux)    ${CC:-cc} $CFLAGS -D_GNU_SOURCE "$game" src/arc.c -o "build/$name" -lX11 -lGL -ldl -lpthread -lm ;;
  headless) engine=src/arc.c; [ -f "$ARC_HEADLESS_OBJ" ] && engine=$ARC_HEADLESS_OBJ   # (tools/run_tests.py has it compiled)
            ${CC:-cc} $CFLAGS -D_GNU_SOURCE -DARC_HEADLESS_ONLY "$game" "$engine" -o "build/${name}_headless" -lpthread -lm ;;
  win)      x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -O2 -ffp-contract=off -Iinclude "$game" src/arc.c -o "build/$name.exe" -static -ld3d11 -ldxguid -lwinmm -luuid ;;
  web|web-small|web-lean) mkdir -p build/web; WOPT="-O2"
            [ "$target" != web ] && WOPT="-Oz -flto -sENVIRONMENT=web --closure 1 --closure-args=--externs=web/externs.js"
            [ "$target" = web-lean ] && WOPT="$WOPT $(python3 tools/web_lean.py "$game" --keep "$WEB_KEEP")"   # (set -e: stops if it fails)
            PRE=""; [ -d assets ] && PRE="--preload-file assets"
            gdir=$(dirname "$game"); [ -z "$PRE" ] && [ "$gdir" != . ] && [ -d "$gdir/assets" ] && PRE="--preload-file $gdir/assets"   # 0.10.18: a sample's own assets (the demo)
            case "$PRE:$gdir" in "--preload-file templates/"*) PRE="$PRE@assets" ;; esac   # 0.10.85: a template runs from its own folder
            [ -n "$WEB_CACHE" ] && [ -d assets ] && PRE="$PRE --use-preload-cache"
            if [ -n "$WEB_PACKS" ] && [ -d assets ]; then   # 0.8.6: a small first package + packs next to the page
              python3 tools/web_packs.py assets build/web build/webstage --packs "$WEB_PACKS"
              PRE="--preload-file build/webstage@/ --use-preload-cache"
            fi
            emcc -std=c11 -Iinclude -Wall $WOPT -ffp-contract=off "$game" src/arc.c -o "build/web/$name.html" --shell-file web/shell.html \
              -sUSE_WEBGL2=1 -sMIN_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456 \
              -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_arc_web_audio_fill,_arc_web_command \
              -sEXPORTED_RUNTIME_METHODS=lengthBytesUTF8,stringToUTF8,HEAPF32 \
              $PRE
            serve_prompt "build/web" "$name.html" ;;
  serve)    serve_now "build/web" "$(basename "${2:-samples/demo/demo.c}" .c).html"; exit 0 ;;
  hot|hot-headless)
            if [ "$target" = hot ]; then HDEF=""; HLIB="-lX11 -lGL"; HN=arc_host; else HDEF="-DARC_HEADLESS_ONLY"; HLIB=""; HN=arc_host_headless; fi
            if [ ! -f "build/$HN" ] || [ src/arc.c -nt "build/$HN" ] || [ -n "$(find src include -newer "build/$HN" 2>/dev/null | head -1)" ]; then
              ${CC:-cc} $CFLAGS -D_GNU_SOURCE -DARC_HOT_HOST $HDEF src/arc.c -o "build/$HN" -rdynamic $HLIB -ldl -lpthread -lm
              echo "built build/$HN"
            fi
            ${CC:-cc} $CFLAGS -fPIC -shared -DARC_HOT_GAME "$game" -o build/libgame.so.tmp && mv build/libgame.so.tmp build/libgame.so
            echo "built build/libgame.so  (run: build/$HN --game build/libgame.so; rebuild to reload)" ;;
  win-hot)  # MinGW: the host exports the engine; the game DLL links against its import library
            x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -O2 -ffp-contract=off -DARC_HOT_HOST ${HOT_HEADLESS:+-DARC_HEADLESS_ONLY} src/arc.c -o build/arc_host.exe -Wl,--out-implib,build/libarc_host.a -ld3d11 -ldxguid -lwinmm -luuid
            x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -O2 -ffp-contract=off -shared -DARC_HOT_GAME "$game" build/libarc_host.a -o build/game.dll
            echo "built build/arc_host.exe + build/game.dll" ;;
  test) shift; exec python3 tools/run_tests.py "$@" ;;   # 0.10.65: every core, the engine compiled once; -j N, --only WORDS, --list
  bench)    shift; ${CC:-cc} $CFLAGS -D_GNU_SOURCE bench/bench.c src/arc.c -o build/bench -lX11 -lGL -ldl -lpthread -lm; exec python3 tools/bench.py --exe build/bench "$@" ;;   # 0.10.69
  relay)    ${CC:-cc} -std=c11 -Wall -Wextra -O2 tools/arc_relay/arc_relay.c -o build/arc_relay && echo "built build/arc_relay"
            if command -v x86_64-w64-mingw32-gcc >/dev/null; then
              x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -O2 tools/arc_relay/arc_relay.c -o build/arc_relay.exe -static -lws2_32 && echo "built build/arc_relay.exe"
            fi ;;
  all)      "$0" linux "$game" "$name"; "$0" headless "$game" "$name"; "$0" test
            command -v x86_64-w64-mingw32-gcc >/dev/null && "$0" win "$game" "$name" || echo "skip win (no mingw)"
            command -v emcc >/dev/null && "$0" web "$game" "$name" || echo "skip web (no emcc)" ;;
  *)  # 0.10.56: a template's or sample's name (or its folder): build it and start it with the rest of the arguments
      leaf=$(basename "$target"); found=""
      for f in "templates/$target/main.c" "samples/$target/$leaf.c" "$target/main.c" "$target/$leaf.c"; do [ -z "$found" ] && [ -f "$f" ] && found=$f; done
      if [ -z "$found" ]; then echo "unknown target: $target. Names: $(ls templates samples | grep -v : | sort -u | tr '\n' ' ')"; exit 1; fi
      shift
      ${CC:-cc} $CFLAGS -D_GNU_SOURCE "$found" src/arc.c -o "build/$leaf" -lX11 -lGL -ldl -lpthread -lm
      echo "built build/$leaf"; [ -n "$ARC_NO_LAUNCH" ] && exit 0
      exe=$PWD/build/$leaf; cd "$(dirname "$found")"; exec "$exe" --console --do "$@" ;;
esac
