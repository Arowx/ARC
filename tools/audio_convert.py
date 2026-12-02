#!/usr/bin/env python3
"""Convert audio files (MP3, OGG, FLAC, WAV, ...) to .qoa (or .opus) for ARC.

    python3 tools/audio_convert.py IN [IN ...] --out DIR [--rate 44100] [--mono]
    python3 tools/audio_convert.py assets_src/audio/*.mp3 --out assets/audio
    python3 tools/audio_convert.py theme.wav --out assets/music --opus [64]     (0.10.24)

0.10.24, --opus [KBPS]: Opus at KBPS kbit/s (default 64 stereo, 40 mono), about two thirds the size of a 96 kbit/s MP3
for the same quality and a tenth of QOA. ARC decodes the music mode of Opus (CELT) itself, so the file is made by
ffmpeg's libopus in "restricted low delay" mode (CELT only, 20 ms frames, 48 kHz) and checked: every packet must be
CELT. Opus files made elsewhere usually use the speech modes (SILK), which ARC refuses: convert them with this.

ARC loads MP3, QOA and 16-bit WAV itself. Use this tool for other formats (OGG, FLAC...), or to turn MP3 into QOA
where decoding cost matters (QOA is cheaper to decode). It uses ffmpeg (on PATH) to decode, then
tools/qoa_encode.c to encode. QOA is ~3.2 bits per sample and sounds clean on music and
voice, but buzzy synthetic effects can come out hissy; any file whose QOA signal-to-noise ratio is below
--min-snr (default 30 dB) is written as 16-bit .wav instead; arc_sound_load() reads both.
The encoder is compiled on first use with cc/gcc/clang (or set QOA_ENCODE to a prebuilt binary).
Files that are already up to date are skipped.
"""
import argparse, os, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def ogg_packets(data):
    """The packets of the first logical stream of an Ogg file (bytes), in order."""
    pos, serial, cur, out = 0, None, b'', []
    while pos + 27 <= len(data) and data[pos:pos + 4] == b'OggS':
        nseg = data[pos + 26]; ser = struct.unpack_from('<I', data, pos + 14)[0]
        lace = data[pos + 27:pos + 27 + nseg]; p = pos + 27 + nseg
        if serial is None: serial = ser
        for L in lace:
            if ser == serial:
                cur += data[p:p + L]
                if L < 255: out.append(cur); cur = b''
            p += L
        pos = p
    return out


def opus_check(path):
    """None when ARC plays this Opus file (Ogg, 1-2 channels, mapping 0, every packet CELT), else the reason."""
    try:
        data = open(path, 'rb').read()
    except OSError as e:
        return str(e)
    pk = ogg_packets(data)
    if len(pk) < 3 or not pk[0].startswith(b'OpusHead'): return 'not an Ogg Opus file'
    if pk[0][9] not in (1, 2) or pk[0][18] != 0: return 'Opus with %d channels / mapping %d (ARC plays mono and stereo)' % (pk[0][9], pk[0][18])
    speech = sum(1 for p in pk[2:] if p and (p[0] >> 3) < 16)
    if speech: return '%d of %d packets use Opus speech modes (SILK/hybrid), which ARC does not decode' % (speech, len(pk) - 2)
    return None


def has_libopus():
    try:
        out = subprocess.run(['ffmpeg', '-hide_banner', '-encoders'], capture_output=True, text=True).stdout
    except OSError:
        return False
    return 'libopus' in out


def encode_opus(src, dst, kbps, rate_unused=0, mono=False):
    """src (anything ffmpeg reads) -> dst .opus that ARC plays; returns a one-line report."""
    cmd = ['ffmpeg', '-v', 'error', '-y', '-i', src, '-map', '0:a:0', '-map_metadata', '-1', '-c:a', 'libopus',
           '-application', 'lowdelay', '-frame_duration', '20', '-vbr', 'on', '-b:a', '%gk' % kbps, '-ar', '48000']
    if mono: cmd += ['-ac', '1']
    subprocess.run(cmd + [dst], check=True)
    bad = opus_check(dst)
    if bad:
        os.remove(dst); raise RuntimeError('%s: %s' % (dst, bad))
    return '%s: Opus %g kbit/s, %d bytes' % (dst, kbps, os.path.getsize(dst))


def encoder():
    exe = os.environ.get('QOA_ENCODE')
    if exe:
        return exe
    exe = os.path.join(HERE, 'bin', 'qoa_encode' + ('.exe' if os.name == 'nt' else ''))
    src = os.path.join(HERE, 'qoa_encode.c')
    if os.path.exists(exe) and os.path.getmtime(exe) >= os.path.getmtime(src):
        return exe
    cc = next((c for c in (os.environ.get('CC'), 'cc', 'gcc', 'clang') if c and shutil.which(c)), None)
    if not cc:
        sys.exit('no C compiler found to build tools/qoa_encode.c (set CC, or QOA_ENCODE to a built binary)')
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    subprocess.run([cc, '-O2', src, '-o', exe, '-lm'], check=True)
    return exe


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('inputs', nargs='+')
    ap.add_argument('--out', required=True)
    ap.add_argument('--rate', type=int, default=0, help='resample to this rate (default: keep)')
    ap.add_argument('--mono', action='store_true', help='mix down to one channel')
    ap.add_argument('--force', action='store_true', help='convert even if the output is newer')
    ap.add_argument('--min-snr', type=float, default=30.0, help='below this QOA quality (dB), keep a .wav instead (0 = always QOA)')
    ap.add_argument('--opus', type=float, nargs='?', const=-1, default=0, metavar='KBPS',
                    help='0.10.24: write .opus (CELT) at KBPS kbit/s (default 64 stereo, 40 mono) instead of .qoa')
    a = ap.parse_args()
    if not shutil.which('ffmpeg'):
        sys.exit('ffmpeg not found on PATH (needed to decode MP3/OGG; https://ffmpeg.org)')
    if a.opus:
        if not has_libopus():
            sys.exit('this ffmpeg has no libopus encoder (needed for --opus; most ffmpeg builds include it)')
        os.makedirs(a.out, exist_ok=True)
        for src in a.inputs:
            base = os.path.join(a.out, os.path.splitext(os.path.basename(src))[0])
            dst = base + '.opus'
            if os.path.abspath(dst) == os.path.abspath(src):
                if opus_check(src) is None: print(f'{dst}: already Opus ARC plays'); continue
                tmp = dst + '.src'; shutil.move(src, tmp); src = tmp
            elif not a.force and os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src) and opus_check(dst) is None:
                print(f'{dst}: up to date'); continue
            kbps = a.opus if a.opus > 0 else (40 if a.mono else 64)
            try:
                print(encode_opus(src, dst, kbps, mono=a.mono))
            except (RuntimeError, subprocess.CalledProcessError) as e:
                sys.exit('ARC error audio_convert: %s' % e)
            for old in (base + '.qoa', base + '.wav'):   # the other outputs of the same source
                if os.path.exists(old) and os.path.abspath(old) != os.path.abspath(src): os.remove(old)
            if src.endswith('.opus.src'): os.remove(src)
        return
    enc = encoder()
    os.makedirs(a.out, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for src in a.inputs:
            base = os.path.join(a.out, os.path.splitext(os.path.basename(src))[0])
            done = [p for p in (base + '.qoa', base + '.wav') if os.path.exists(p)]
            if not a.force and done and os.path.getmtime(done[0]) >= os.path.getmtime(src):
                print(f'{done[0]}: up to date'); continue
            wav = os.path.join(tmp, 'x.wav')
            cmd = ['ffmpeg', '-v', 'error', '-y', '-i', src, '-c:a', 'pcm_s16le']
            if a.rate: cmd += ['-ar', str(a.rate)]
            if a.mono: cmd += ['-ac', '1']
            subprocess.run(cmd + [wav], check=True)
            for p in done:                        # the old output, whichever format it was
                os.remove(p)
            out = subprocess.run([enc, wav, base + '.qoa'], check=True, capture_output=True, text=True).stdout.strip()
            m = re.search(r'snr ([0-9.]+)', out)
            if m and float(m.group(1)) < a.min_snr:
                os.remove(base + '.qoa'); shutil.copyfile(wav, base + '.wav')
                print(f'{base}.wav: kept as WAV (QOA would be {m.group(1)} dB)')
            else:
                print(out)


if __name__ == '__main__':
    main()
