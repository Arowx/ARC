@echo off
rem ARC build for Windows with Visual Studio (run from a "Developer Command Prompt" or "x64 Native Tools" prompt).
rem   build.bat                 -> build\demo.exe   (samples\demo\demo.c, Direct3D 11)
rem   build.bat path\game.c     -> build\game.exe
rem   build.bat fps [args]      -> builds that template or sample and starts it (0.10.56): templates\fps, build\fps.exe.
rem                                Words are a command for the game, -- flags are its flags:
rem                                  build.bat fps fps on       build.bat fps set haze 0 --size 1920x1080 --fps
rem                                  build.bat fps "fps on; wave 3"
rem                                A name that is both means the template; samples\deck is the sample. With arguments,
rem                                build.bat path\game.c starts it too. ARC_NO_LAUNCH=1 only builds.
rem                                In the game the key left of 1 opens the console (0.10.57).
rem   build.bat test [args]     -> all of ARC's tests, on every core (0.10.65); full log in build\test.log, summary at the end
rem                                -j 4: at most 4 at once; --only water: only those; --list: what there is
rem   build.bat bench [args]    -> the benchmark (0.10.69): ARC's features one at a time in a window, with the graphics card's time for
rem                                each, and the kinds of anti-aliasing compared; kept in bench\results and compared with the last run.
rem                                --quick, --only aa,light, --size 2560x1440, --note "new driver", --list: tools\bench.py
rem   build.bat web-small [game.c]  the same, about a fifth less code to download; a little slower to run (0.10.74, docs\WEB.md)
rem   build.bat web-lean [game.c]   web-small without the parts of ARC the game does not use: up to half the code (0.10.75, docs\WEB.md)
rem   build.bat web [game.c]    -> build\web\game.html (+ .js .wasm), WebGL2 (0.9.6; needs emsdk: emcc on PATH, in EMSDK,
rem                                C:\emsdk or %USERPROFILE%\emsdk), then asks "Serve ... and open it in the browser now?
rem                                [Y/N]" (0.10.19; No after 15 s; ARC_NO_LAUNCH=1 never asks): tools\web_serve.py
rem   build.bat android [game]    -> build\android\NAME.apk, installed on the phone that is plugged in and started (0.10.96, docs\ANDROID.md);
rem                                --build: only build; --args "--fps": the game's flags; --check: is everything there
rem   build.bat serve [game.c]  -> serve build\web and open the page in the browser (Ctrl+C stops the server)
rem   build.bat post-d3d        -> the post test in a window on Direct3D 11 (not the software renderer), standard depth then
rem                                reversed (which is compared with standard); pictures in build\postd3d
rem   build.bat relay           -> build\arc_relay.exe, the online host for turn-based sessions (0.8.5, docs\RELAY.md)
rem   build.bat hot [game.c]    -> hot reload: build\arc_host.exe (the engine, built once) + build\game.dll (the game).
rem                                Start build\arc_host.exe, edit the game, run "build.bat hot game.c" again: the
rem                                running program loads the new code. "build.bat hot-host" rebuilds the host.
rem No CMake and no libraries: one cl.exe call. Only Windows system libraries are linked.
setlocal
set "FOUND="
cd /d "%~dp0"
if not exist build mkdir build
set "WOPT=-O2"
if /i "%1"=="web" goto web
if /i "%1"=="web-small" (set WOPT=-Oz -flto -sENVIRONMENT=web --closure 1 "--closure-args=--externs=web/externs.js"& goto web)
if /i "%1"=="web-lean" (set WOPT=-Oz -flto -sENVIRONMENT=web --closure 1 "--closure-args=--externs=web/externs.js"& set "WEB_LEAN=1"& goto web)
if /i "%1"=="serve" goto serve
if /i "%1"=="android" goto android
rem Find the MSVC compiler: use it if it's already on PATH, otherwise locate Visual Studio with vswhere and
rem load vcvars64.bat (so this works from plain PowerShell or cmd too).
where cl >nul 2>nul && goto :have_cl
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo Visual Studio not found - install "Desktop development with C++" or run from a Developer Command Prompt & exit /b 1)
set "VSPATH="
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%I"
if not defined VSPATH (echo Visual Studio C++ tools not found - install "Desktop development with C++" & exit /b 1)
echo Setting up MSVC from "%VSPATH%"
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul || (echo vcvars64.bat failed & exit /b 1)
where cl >nul 2>nul || (echo cl.exe still not found after vcvars64.bat & exit /b 1)
:have_cl
set CFLAGS=/nologo /std:c11 /O2 /W3 /MT /D_CRT_SECURE_NO_WARNINGS /Iinclude
set LIBS=d3d11.lib dxguid.lib winmm.lib user32.lib gdi32.lib
if /i "%1"=="test" goto testsum
if /i "%1"=="bench" goto bench
if /i "%1"=="relay" goto relay
if /i "%1"=="hot" goto hot
if /i "%1"=="hot-host" goto hothost
if /i "%1"=="post-d3d" goto postd3d
set "GAME=%~1"
set "RUN="
set "ARGS="
for /f "tokens=1,*" %%A in ("%*") do set ARGS=%%B
if "%GAME%"=="" set GAME=samples\demo\demo.c
if defined ARGS set RUN=1
for %%F in ("%GAME%") do set "NAME=%%~nF"
for %%F in ("%GAME%") do set "LEAF=%%~nxF"
rem a name (fps) or a folder (samples\deck): that game, built and started
if exist "%GAME%\%LEAF%.c" set "FOUND=%GAME%\%LEAF%.c"
if exist "%GAME%\main.c" set "FOUND=%GAME%\main.c"
if exist "samples\%GAME%\%LEAF%.c" set "FOUND=samples\%GAME%\%LEAF%.c"
if exist "templates\%GAME%\main.c" set "FOUND=templates\%GAME%\main.c"
if defined FOUND set "GAME=%FOUND%"
if defined FOUND set "NAME=%LEAF%"
if defined FOUND set RUN=1
if not exist "%GAME%" goto usage
cl %CFLAGS% "%GAME%" src\arc.c /Fo:build\ /Fe:build\%NAME%.exe /link %LIBS% || exit /b 1
echo built build\%NAME%.exe
if not defined RUN exit /b 0
if defined ARC_NO_LAUNCH exit /b 0
rem from the game's own folder, where its assets are; --do: the words up to the first -- flag are a command
set "EXE=%CD%\build\%NAME%.exe"
for %%F in ("%GAME%") do cd /d "%%~dpF"
"%EXE%" --console --do %ARGS%
exit /b %ERRORLEVEL%

:usage
echo "%GAME%" is not a game or a file. Use: build.bat [name [args] ^| game.c ^| test ^| bench ^| web [game.c] ^| android [game] ^| post-d3d ^| relay ^| hot [game.c] ^| hot-host]
echo names:
for %%D in (templates samples) do for /d %%F in (%%D\*) do echo   %%~nxF   (%%F)
exit /b 1

:relay
cl /nologo /std:c11 /O2 /W3 /MT /D_CRT_SECURE_NO_WARNINGS /D_WINSOCK_DEPRECATED_NO_WARNINGS tools\arc_relay\arc_relay.c /Fo:build\ /Fe:build\arc_relay.exe /link ws2_32.lib || exit /b 1
echo built build\arc_relay.exe
exit /b 0

:testsum
rem 0.10.65: every core, the engine compiled once; the log and the summary are the script's work
set "ARGS="
for /f "tokens=1,*" %%A in ("%*") do set ARGS=%%B
python tools\run_tests.py %ARGS%
exit /b %ERRORLEVEL%

:bench
cl %CFLAGS% bench\bench.c src\arc.c /Fo:build\ /Fe:build\bench.exe /link %LIBS% || exit /b 1
set "ARGS="
for /f "tokens=1,*" %%A in ("%*") do set ARGS=%%B
python tools\bench.py --exe build\bench.exe %ARGS%
exit /b %ERRORLEVEL%

:hothost
if exist build\arc_host.exe del build\arc_host.exe
:hot
rem hot builds share one C runtime (/MD) so memory can pass between the host and the game
set HFLAGS=/nologo /std:c11 /O2 /W3 /MD /D_CRT_SECURE_NO_WARNINGS
set GAME=%2
if "%GAME%"=="" set GAME=samples\hot\hot.c
if not exist build\hot mkdir build\hot
if not exist build\arc_host.exe (
  cl %HFLAGS% /DARC_HOT_HOST src\arc.c /Fo:build\hot\ /Fe:build\arc_host.exe /link %LIBS% /IMPLIB:build\hot\arc_host.lib || exit /b 1
  echo built build\arc_host.exe
)
rem a fresh PDB name each time: a debugger may hold the last one open
cl %HFLAGS% /LD /DARC_HOT_GAME "%GAME%" build\hot\arc_host.lib /Fo:build\hot\ /Fe:build\hot\game_new.dll /link /PDB:build\hot\game_%RANDOM%.pdb || exit /b 1
move /y build\hot\game_new.dll build\game.dll >nul
echo built build\game.dll  (run build\arc_host.exe; build again to reload the code)
exit /b 0

:serve
set "GAME=%~2"
if "%GAME%"=="" set GAME=samples\demo\demo.c
for %%F in ("%GAME%") do set NAME=%%~nF
if not exist build\web\%NAME%.html (echo build\web\%NAME%.html not built yet - run build.bat web %GAME% & exit /b 1)
goto web_serve

rem ---- web: Emscripten, the same flags as build.sh web (emcc.bat, so every call is "call emcc") ----
:web
set "GAME=%~2"
if "%GAME%"=="" set GAME=samples\demo\demo.c
if not exist "%GAME%" (echo "%GAME%" is not a file & exit /b 1)
for %%F in ("%GAME%") do set NAME=%%~nF
where emcc >nul 2>nul
if not errorlevel 1 goto web_have_emcc
if not defined EMSDK if exist "C:\emsdk\emsdk_env.bat" set "EMSDK=C:\emsdk"
if not defined EMSDK if exist "%USERPROFILE%\emsdk\emsdk_env.bat" set "EMSDK=%USERPROFILE%\emsdk"
if not defined EMSDK (echo emcc not found - install emsdk in C:\emsdk, or set EMSDK to its folder & exit /b 1)
echo Setting up Emscripten from "%EMSDK%"
call "%EMSDK%\emsdk_env.bat" >nul 2>nul
where emcc >nul 2>nul
if errorlevel 1 set "PATH=%EMSDK%\upstream\emscripten;%EMSDK%;%PATH%"
where emcc >nul 2>nul
if errorlevel 1 (echo emcc still not found after "%EMSDK%\emsdk_env.bat" - run "emsdk install latest" and "emsdk activate latest" there & exit /b 1)
:web_have_emcc
if not exist build\web mkdir build\web
set "PRELOAD="
if exist assets set "PRELOAD=--preload-file assets"
rem 0.10.85: without an assets folder here, the one beside the game; a template runs from its own folder, so it finds it as assets/
for %%F in ("%GAME%") do set "GFILE=%%~nxF"
set "GDIR=%GAME:\=/%"
call set "GDIR=%%GDIR:/%GFILE%=%%"
if not defined PRELOAD if exist "%GDIR%/assets" set "PRELOAD=--preload-file %GDIR%/assets"
if not exist assets if /i "%GDIR:~0,10%"=="templates/" if defined PRELOAD set "PRELOAD=%PRELOAD%@assets"
set "WLEAN="
if "%WEB_LEAN%"=="1" for /f "usebackq delims=" %%L in (`python tools\web_lean.py "%GAME%" --keep "%WEB_KEEP%"`) do set "WLEAN=%%L"
if "%WEB_LEAN%"=="1" if not defined WLEAN (echo tools\web_lean.py failed & exit /b 1)
call emcc -std=c11 -Iinclude -Wall %WOPT% %WLEAN% -ffp-contract=off "%GAME%" src\arc.c -o build\web\%NAME%.html --shell-file web\shell.html -sUSE_WEBGL2=1 -sMIN_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456 "-sEXPORTED_FUNCTIONS=_main,_malloc,_free,_arc_web_audio_fill,_arc_web_command" "-sEXPORTED_RUNTIME_METHODS=lengthBytesUTF8,stringToUTF8,HEAPF32" %PRELOAD% || exit /b 1
echo built build\web\%NAME%.html
rem ARC 0.10.19: offer to serve it and open the browser (No after 15 s; never with ARC_NO_LAUNCH; "build.bat serve" serves again)
if defined ARC_NO_LAUNCH (echo serve it: python tools\web_serve.py build\web --open %NAME%.html & exit /b 0)
choice /c YN /n /t 15 /d N /m "Serve build\web and open %NAME%.html in the browser now? [Y/N] "
if errorlevel 2 (echo serve it later: build.bat serve %GAME% & exit /b 0)
:web_serve
set "PY=python"
where python >nul 2>nul
if errorlevel 1 set "PY=py -3"
%PY% tools\web_serve.py build\web --open %NAME%.html
exit /b 0

rem ---- Android (0.10.96, docs\ANDROID.md): built with the NDK, put on the phone that is plugged in, started ----
:android
set "PY=python"
where python >nul 2>nul
if errorlevel 1 set "PY=py -3"
set "AARGS="
for /f "tokens=1,*" %%A in ("%*") do set AARGS=%%B
%PY% tools\android_build.py %AARGS%
exit /b %ERRORLEVEL%

rem ---- the post test on Direct3D 11: standard depth, then reversed compared with it ----
:postd3d
cl %CFLAGS% tests\test_post.c src\arc.c /Fo:build\ /Fe:build\post_d3d.exe /link %LIBS% || exit /b 1
if not exist build\postd3d mkdir build\postd3d
pushd build\postd3d
echo ---- standard depth ----
..\post_d3d.exe --render-all --msaa 0 --frames 400 > standard.log 2>&1
findstr /c:"ARC test" /c:"backend=" /c:"compressed texel" standard.log
echo ---- reversed depth ----
..\post_d3d.exe --render-all --msaa 0 --frames 400 --depth-mode reversed > reversed.log 2>&1
findstr /c:"ARC test" /c:"reversed vs standard" /c:"backend=" /c:"compressed texel" reversed.log
popd
echo full logs: build\postd3d\standard.log and build\postd3d\reversed.log
exit /b 0
