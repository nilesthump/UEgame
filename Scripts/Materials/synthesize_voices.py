"""Render the seven approved 0.1.0 cues with a local VoxCPM2 CPU build."""
import argparse
import csv
import os
import re
import subprocess
import time
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CACHE = ROOT / ".build/b13-voxcpm2"
RAW = ROOT / "Assets/Generated/B13-Voices/0.1.0"
TEXT = ROOT / "spec/contracts/narrative/TEXT.csv"
REQUEST = ROOT / "spec/contracts/art/REQUEST-0.1.0.md"
ANCHOR = "NAR-0008"
# Render this speaker first. The short line itself is the only reference.
DESIGN = {
    ANCHOR: ("教师", 317, "青年男性，温厚清朗的中低音，轻声挽留，语气诚恳，自然的标准普通话"),
    "NAR-0001": ("镇民甲", 491, "录音棚纯净干声，单人近讲，三十多岁的男性，嗓音略粗，语气放松，像和邻居随口聊两句，普通话"),
    "NAR-0002": ("镇民乙", 226, "年轻女性，清亮柔和，和朋友闲聊，带一点好奇，自然的普通话"),
    "NAR-0007": ("镇民丙", 623, "只有一个人近距离说话，清晰干净的干声，四十多岁的女性，声音偏低，轻声和熟人闲聊，有点感慨，口语化的普通话"),
    "NAR-0003": ("教师", 317, ""),
    "NAR-0005": ("教师", 317, ""),
    "NAR-0006": ("教师", 317, ""),
}


def approved():
    request = REQUEST.read_text(encoding="utf-8-sig")
    rows = {}
    with TEXT.open(encoding="utf-8-sig", newline="") as f:
        for row in csv.DictReader(f):
            name = row["id"]
            if name not in DESIGN:
                continue
            cue = "CUE-" + name
            revision = 1 if name == ANCHOR else 2
            binding = (name, cue, DESIGN[name][0], str(revision))
            requested = [tuple(x.strip() for x in line.strip("|").split("|"))
                         for line in request.splitlines() if line.startswith("|")]
            if (name in rows or row["status"] != "final" or not row["text"].strip()
                    or row["speaker"] != DESIGN[name][0] or requested.count(binding) != 1
                    or re.findall(r"CueId=(CUE-NAR-\d+)", row["production_notes"]) != [cue]):
                raise ValueError("Check approved text and audio request for " + name)
            rows[name] = (row["text"], revision)
    if rows.keys() != DESIGN.keys():
        raise ValueError("Missing approved segment")
    return rows


def render(name, text, cache, raw):
    _, seed, style = DESIGN[name]
    output = raw / (name + ".wav")
    if output.exists():
        raise FileExistsError(output)
    command = [str(cache / "build/bin/voxcpm2-cli"), "--cpu", "--steps", "400",
               "--timesteps", "10", "--cfg", "2", "--temperature", "1", "--seed", str(seed)]
    if not style:
        ref = raw / (ANCHOR + ".wav")
        if not ref.is_file():
            raise FileNotFoundError(ref)
        command += ["--reference", str(ref)]
    command += ["--text", f"({style}){text}" if style else text, "--output", str(output),
                str(cache / "VoxCPM2-BaseLM-Q8_0.gguf"), str(cache / "VoxCPM2-Acoustic-F16.gguf")]
    # The CLI echoes prompts and full lines. Discard both streams and never
    # include the command line or a subprocess exception in a report.
    print("Rendering", name, flush=True)
    start = time.monotonic()
    process = subprocess.run(command, cwd=raw, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if process.returncode:
        raise RuntimeError(f"{name} synthesis failed ({process.returncode})")
    with wave.open(str(output), "rb") as sound:
        if (sound.getnchannels(), sound.getframerate(), sound.getsampwidth()) != (1, 48000, 2):
            raise ValueError(f"{name} unexpected format")
        print(name, f"{sound.getnframes()/48000:.3f}s in {time.monotonic()-start:.1f}s", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=CACHE)
    parser.add_argument("--raw", type=Path, default=RAW)
    parser.add_argument("--only", choices=list(DESIGN), nargs="+")
    options = parser.parse_args()
    if hasattr(os, "sched_getaffinity"):
        os.sched_setaffinity(0, sorted(os.sched_getaffinity(0))[:3])
    os.environ.update(OMP_THREAD_LIMIT="3", OMP_NUM_THREADS="3", OPENBLAS_NUM_THREADS="3")
    rows = approved()
    raw = options.raw.resolve()
    raw.mkdir(exist_ok=True, parents=True)
    for name in DESIGN:
        if not options.only or name in options.only:
            render(name, rows[name][0], options.cache.resolve(), raw)


if __name__ == "__main__":
    main()
