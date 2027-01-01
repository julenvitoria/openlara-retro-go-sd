#!/usr/bin/env python3
"""
Add the tracks missing in TRACKS.AD4, taken from your own copy of Tomb Raider 1.

  python3 scripts/music_to_ad4.py TRACKS.AD4 -o NEW.AD4 --data /path/to/DATA
  python3 scripts/music_to_ad4.py TRACKS.AD4 -o NEW.AD4 --cd game.cue
  python3 scripts/music_to_ad4.py TRACKS.AD4 -o NEW.AD4 --tracks /path/to/music

  --data    folder with the .PHD levels of the PC game: voices of the bosses
  --cd      CD of the PC game: .cue (or .ins) file, or a folder with its audio
            tracks (the number in the name is the one on the CD, 2..10):
            ambient sound of the levels and sound of the four cutscenes
  --tracks  folder with audio files numbered like the game does (track57.flac)

The sources can be mixed in one call. Tracks that are not given stay as they are.
Needs ffmpeg and a C compiler (cc).
"""

from __future__ import annotations

import argparse
import io
import re
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
AD4_SRC = ROOT / "third_party/OpenLara/src/platform/gba/packer/ad4/ad4.c"

RATE = 11025  # SND_OUTPUT_FREQ of the G&W
MAX_TRACKS = 256
TABLE = struct.Struct(f"<{MAX_TRACKS * 2}I")
GAIN = "-0.5"  # dB, like the tracks of the GBA version
AUDIO_EXTS = (".wav", ".flac", ".ogg", ".mp3", ".opus", ".m4a", ".aif", ".aiff")

# samples of the PC levels -> track
VOICES = {199: 51, 200: 52, 201: 53, 202: 54, 203: 55, 204: 56}
VOICE_RMS = 3000  # as loud as the voice of the GYM tracks

# tracks of the PC CD -> track
CD_AMBIENT = {3: 57, 4: 58, 5: 59, 6: 60}
CD_CUTSCENES = (7, 8, 9, 10)
CUTSCENE_SECONDS = {22: 63.0, 23: 53.3, 24: 13.3, 25: 33.3}


def ffmpeg_pcm(args: list[str], data: bytes | None = None) -> bytes:
    cmd = ["ffmpeg", "-v", "error", *args, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"]
    if data is None:
        return subprocess.run(cmd, check=True, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE).stdout
    return subprocess.run(cmd, check=True, input=data, stdout=subprocess.PIPE).stdout


def seconds(pcm: bytes) -> float:
    return len(pcm) / 2 / RATE


def level_samples(data: bytes):
    """Return the map, the sounds, the samples and the offsets at the end of a .PHD"""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from phd_to_demo import demo_end

    pos = demo_end(data)
    sound_map = struct.unpack_from("<256h", data, pos)
    pos += 512
    count = struct.unpack_from("<I", data, pos)[0]
    pos += 4
    infos = [struct.unpack_from("<HHHH", data, pos + i * 8) for i in range(count)]
    pos += count * 8
    size = struct.unpack_from("<I", data, pos)[0]
    samples = data[pos + 4:pos + 4 + size]
    pos += 4 + size
    count = struct.unpack_from("<I", data, pos)[0]
    offsets = struct.unpack_from(f"<{count}I", data, pos + 4)
    return sound_map, infos, samples, offsets


def same_loudness(pcm: bytes) -> bytes:
    import array

    a = array.array("h", pcm)
    if not a:
        return pcm
    rms = (sum(x * x for x in a) / len(a)) ** 0.5
    gain = min(VOICE_RMS / max(rms, 1), 32000 / max(1, max(abs(x) for x in a)))
    return array.array("h", (int(x * gain) for x in a)).tobytes()


def from_levels(folder: Path) -> dict[int, bytes]:
    out: dict[int, bytes] = {}
    for path in sorted(folder.iterdir()):
        if path.suffix.upper() != ".PHD":
            continue
        try:
            sound_map, infos, samples, offsets = level_samples(path.read_bytes())
        except (struct.error, IndexError):
            print(f"{path.name}: not a level of Tomb Raider 1")
            continue
        for sound, track in VOICES.items():
            if sound_map[sound] < 0 or track in out:
                continue
            wav = samples[offsets[infos[sound_map[sound]][0]]:]
            wav = wav[:8 + struct.unpack_from("<I", wav, 4)[0]]
            with wave.open(io.BytesIO(wav)):
                pass
            out[track] = same_loudness(ffmpeg_pcm(["-f", "wav", "-i", "-"], wav))
    return out


def number_of(path: Path) -> int | None:
    m = re.search(r"\d+", path.stem)
    return int(m.group()) if m else None


def from_files(folder: Path) -> dict[int, bytes]:
    out: dict[int, bytes] = {}
    for path in sorted(folder.iterdir()):
        n = number_of(path)
        if path.suffix.lower() in AUDIO_EXTS and n and n < MAX_TRACKS:
            out[n] = ffmpeg_pcm(["-i", str(path)])
    return out


def from_cue(cue: Path) -> dict[int, bytes]:
    """Audio tracks of a CD image: one .bin for everything or a file for each track"""
    tracks: list[dict] = []
    name = ""
    binary = False
    for line in cue.read_text(errors="replace").splitlines():
        word = line.split()
        if not word:
            continue
        key = word[0].upper()
        if key == "FILE":
            m = re.match(r'\s*FILE\s+(?:"([^"]+)"|(\S+))\s+(\S+)', line, re.I)
            name, binary = m.group(1) or m.group(2), m.group(3).upper() == "BINARY"
        elif key == "TRACK":
            kind = word[2].upper()
            size = 2352 if kind == "AUDIO" else int(kind.split("/")[1])
            tracks.append({"n": int(word[1]), "audio": kind == "AUDIO", "size": size,
                           "file": name, "binary": binary, "index": {}})
        elif key == "INDEX":
            m, s, f = (int(x) for x in word[2].split(":"))
            tracks[-1]["index"][int(word[1])] = (m * 60 + s) * 75 + f

    def find(name: str) -> Path:
        for p in cue.parent.iterdir():
            if p.name.lower() == name.lower():
                return p
        sys.exit(f"{cue.name}: {name} not found")

    out: dict[int, bytes] = {}
    base: dict[str, tuple[int, int]] = {}  # file -> sector and byte of the last track
    for i, t in enumerate(tracks):
        first = min(t["index"].values())
        sector, byte = base.get(t["file"], (0, 0))
        if t["file"] in base:
            byte += (first - sector) * tracks[i - 1]["size"]
        base[t["file"]] = (first, byte)
        if not t["audio"]:
            continue
        path = find(t["file"])
        if not t["binary"]:
            out[t["n"]] = ffmpeg_pcm(["-i", str(path)])
            continue
        start = byte + (t["index"][1] - first) * 2352
        end = path.stat().st_size
        if i + 1 < len(tracks) and tracks[i + 1]["file"] == t["file"]:
            end = byte + (min(tracks[i + 1]["index"].values()) - first) * 2352
        with path.open("rb") as f:
            f.seek(start)
            raw = f.read(end - start)
        out[t["n"]] = ffmpeg_pcm(["-f", "s16le", "-ar", "44100", "-ac", "2", "-i", "-"], raw)
    return out


def from_cd(path: Path) -> dict[int, bytes]:
    cd = from_files(path) if path.is_dir() else from_cue(path)
    out = {track: cd[n] for n, track in CD_AMBIENT.items() if n in cd}
    # each cutscene has a different length: nobody has to trust the order of the CD
    scenes = [n for n in CD_CUTSCENES if n in cd]
    if len(scenes) == len(CUTSCENE_SECONDS):
        scenes.sort(key=lambda n: len(cd[n]))
        for n, track in zip(scenes, sorted(CUTSCENE_SECONDS, key=CUTSCENE_SECONDS.get)):
            out[track] = cd[n]
            off = seconds(cd[n]) - CUTSCENE_SECONDS[track]
            note = "" if abs(off) < 5 else "  <- CHECK IT, the length is not the one of the cutscene"
            print(f"CD track {n} ({seconds(cd[n]):.1f} s) -> cutscene {track} "
                  f"({CUTSCENE_SECONDS[track]:.1f} s){note}")
    elif scenes:
        print("The four tracks of the cutscenes (7..10) are needed together, skipped")
    if not out:
        sys.exit(f"{path}: no audio tracks 3..10 of the PC CD")
    return out


def encode(tracks: dict[int, bytes]) -> dict[int, bytes]:
    out: dict[int, bytes] = {}
    with tempfile.TemporaryDirectory() as tmp:
        exe, raw, ad4 = (str(Path(tmp) / n) for n in ("ad4", "in.raw", "out.ad4"))
        subprocess.run(["cc", "-O2", "-o", exe, str(AD4_SRC), "-lm"], check=True)
        for n, pcm in sorted(tracks.items()):
            Path(raw).write_bytes(pcm)
            subprocess.run([exe, raw, ad4, GAIN], check=True, stdout=subprocess.DEVNULL)
            out[n] = Path(ad4).read_bytes()
    return out


def read_ad4(data: bytes) -> dict[int, bytes]:
    table = TABLE.unpack_from(data)
    return {i: data[table[i * 2]:table[i * 2] + table[i * 2 + 1]]
            for i in range(MAX_TRACKS) if table[i * 2 + 1]}


def write_ad4(tracks: dict[int, bytes]) -> bytes:
    table, body, offset = [], [], TABLE.size
    for i in range(MAX_TRACKS):
        data = tracks.get(i, b"")
        table += [offset if data else 0, len(data)]
        body.append(data)
        offset += len(data)
    return TABLE.pack(*table) + b"".join(body)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ad4", type=Path, help="TRACKS.AD4 to start from")
    ap.add_argument("-o", "--output", type=Path, required=True)
    ap.add_argument("--data", type=Path)
    ap.add_argument("--cd", type=Path)
    ap.add_argument("--tracks", type=Path)
    args = ap.parse_args()

    new: dict[int, bytes] = {}
    for source, read in ((args.data, from_levels), (args.cd, from_cd), (args.tracks, from_files)):
        if source:
            new.update(read(source))
    if not new:
        sys.exit("nothing to add: use --data, --cd or --tracks")

    tracks = read_ad4(args.ad4.read_bytes())
    for n, data in encode(new).items():
        print(f"track {n}: {seconds(new[n]):.1f} s{' (replaced)' if n in tracks else ''}")
        tracks[n] = data
    data = write_ad4(tracks)
    args.output.write_bytes(data)
    print(f"{args.output}: {len(tracks)} tracks, {len(data)} bytes")


if __name__ == "__main__":
    main()
