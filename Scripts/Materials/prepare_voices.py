"""Finish Mandarin source WAVs and verify the one-to-one Unreal import table."""
from array import array
from argparse import ArgumentParser
import csv
import math
from pathlib import Path
import sys
import wave

from synthesize_voices import DESIGN, RAW, ROOT, approved

OUT = ROOT / "Assets/Audio/Voices"
RECORD = ROOT / "Assets/Provenance/Audio/Voices-0.1.0.import.csv"
RATE = 48000
MS = RATE // 1000
PEAK = 32768 * 10 ** (-3 / 20)
TARGET = 32768 * 10 ** (-22 / 20)


def read_pcm(path):
    with wave.open(str(path), "rb") as f:
        if (f.getnchannels(), f.getframerate(), f.getsampwidth(), f.getcomptype()) != (1, RATE, 2, "NONE"):
            raise ValueError(f"{path.name}: expected PCM16, 48 kHz, mono")
        data = array("h", f.readframes(f.getnframes()))
        if sys.byteorder != "little":
            data.byteswap()
        if len(data) != f.getnframes() or len(data) < RATE // 2:
            raise ValueError(f"{path.name}: incomplete or too short")
        if min(data) <= -32767 or max(data) >= 32767:
            raise ValueError(f"{path.name}: clipped")
        return data


def write_pcm(path, samples):
    data = samples[:]
    if sys.byteorder != "little":
        data.byteswap()
    with wave.open(str(path), "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        f.writeframes(data.tobytes())


def rms(samples):
    return math.sqrt(sum(x * x for x in samples) / len(samples))


def db(value):
    return 20 * math.log10(max(1e-9, value / 32768))


def speech(samples):
    window = 5 * MS
    threshold = rms(samples) * 10 ** (-30 / 20)
    spans = [i for i in range(0, len(samples), window)
             if rms(samples[i:i + window]) > threshold]
    if not spans:
        raise ValueError("No measurable speech")
    return spans[0], min(len(samples), spans[-1] + window)


def finish(samples, name):
    if name == "NAR-0007":
        # Only this selected take has a low rustle before the first word.
        # Preserve the quiet attack at 1.275 s and fade up from silence.
        onset = 1275 * MS
        if not (-55 > db(rms(samples[onset - 70 * MS:onset - 15 * MS]))
                and db(rms(samples[onset:onset + 25 * MS])) > -42):
            raise ValueError("NAR-0007: recheck onset before trimming this take")
        samples = samples[onset - 70 * MS:]
        for i in range(70 * MS):
            phase = max(0, i - 55 * MS) / (15 * MS)
            samples[i] = round(samples[i] * (1 - math.cos(math.pi * phase)) / 2)
    start, end = speech(samples)
    # Preserve breath and articulation. Only shorten quiet outer margins.
    tail = {"NAR-0002": 210, "NAR-0008": 180}.get(name, 120)
    left = 0 if name == "NAR-0007" else start - 60 * MS
    right = end + tail * MS
    data = array("h", [0]) * max(0, -left)
    data.extend(samples[max(left, 0):right])
    data.extend(array("h", [0]) * max(0, right - len(samples)))
    first, last = max(0, -left), len(data) - 1 - max(0, right - len(samples))
    for i in range(2 * MS):
        gain = (1 - math.cos(math.pi * i / (2 * MS))) / 2
        data[first + i] = round(data[first + i] * gain)
    for i in range(10 * MS):
        gain = (1 - math.cos(math.pi * i / (10 * MS))) / 2
        data[last - i] = round(data[last - i] * gain)

    gain = TARGET / rms(data)
    for _ in range(4):
        out = limit(data, gain)
        measured = rms(out)
        if measured >= TARGET * .99:
            break
        gain *= TARGET / measured
    return out


def limit(data, gain):
    # Constrain both endpoints of each 5 ms interpolation interval. The
    # envelope looks 10 ms ahead and recovers over the following 70 ms.
    hop = 5 * MS
    blocks = [max(map(abs, data[i:i + hop])) for i in range(0, len(data), hop)]
    levels = [gain] * (len(blocks) + 1)
    for i, peak in enumerate(blocks):
        if peak * gain <= PEAK:
            continue
        reduction = gain - PEAK / peak
        for j in range(max(0, i - 2), min(len(levels), i + 16)):
            mix = max((i - j) / 2, (j - i - 1) / 14, 0)
            levels[j] = min(levels[j], gain - reduction * (1 + math.cos(math.pi * mix)) / 2)
    out = array("h")
    for j, sample in enumerate(data):
        i, offset = divmod(j, hop)
        local = levels[i] + (levels[i + 1] - levels[i]) * offset / hop
        out.append(round(sample * local))
    return out


def describe(name, revision, data):
    speaker, _, _ = DESIGN[name]
    cue = "CUE-" + name
    asset = cue.replace("-", "_")
    start, end = speech(data)
    peak, level = db(max(map(abs, data))), db(rms(data))
    if (peak > -2.99 or not -22.5 <= level <= -21.8 or data[0] or data[-1]
            or not 25 * MS <= start <= 180 * MS or not 50 * MS <= len(data) - end <= 230 * MS):
        raise ValueError(f"{name}: check level ({peak:.2f}, {level:.2f}) or margins ({start}, {len(data)-end})")
    return dict(SegmentId=name, CueId=cue, Speaker=speaker, ContentRevision=revision,
                AudioRevision=1, SourceFile=f"Assets/Audio/Voices/{asset}.wav",
                AssetName=asset, ObjectPath=f"/Game/UEgame/Audio/Voices/{asset}",
                ContentFile=f"Content/UEgame/Audio/Voices/{asset}.uasset",
                Format="PCM_S16LE", Hz=RATE, Channels=1, Frames=len(data), Seconds=f"{len(data)/RATE:.6f}",
                Loop="false", PeakDBFS=f"{peak:.2f}", RmsDBFS=f"{level:.2f}", ClippedSamples=0,
                HeadMs=f"{start / MS:.1f}", TailMs=f"{(len(data)-end) / MS:.1f}",
                Provenance="Assets/Provenance/Audio/Voices-0.1.0.md", Attribution="NoModelCreditRequired",
                SourceListening="NotRun", ValidatedSoundRevision="")


def records(raw=None, retakes=None):
    result = []
    for name, (_, revision) in sorted(approved().items()):
        path = OUT / ("CUE_" + name.replace("-", "_") + ".wav")
        if raw:
            take = retakes if retakes and name in {"NAR-0001", "NAR-0007"} else raw
            source = read_pcm(take / (name + ".wav"))
            print(name, "raw", len(source), f"{db(max(map(abs, source))):.2f}", f"{db(rms(source)):.2f}")
            data = finish(source, name)
        else:
            data = read_pcm(path)
        result.append((path, data, describe(name, revision, data)))
    return result


def build(raw, retakes):
    sources = records(raw, retakes)
    OUT.mkdir(parents=True, exist_ok=True)
    for path, data, _ in sources:
        if not path.is_file() or read_pcm(path) != data:
            write_pcm(path, data)
    with RECORD.open("w", encoding="utf-8", newline="") as f:
        table = csv.DictWriter(f, fieldnames=sources[0][2].keys(), lineterminator="\n")
        table.writeheader()
        table.writerows(row for _, _, row in sources)


def check():
    sources = records()
    if {p for p, _, _ in sources} != {p for p in OUT.rglob("*") if p.suffix.lower() == ".wav"}:
        raise ValueError("Missing or orphaned WAV")
    expected = [{k: str(v) for k, v in row.items()} for _, _, row in sources]
    with RECORD.open(encoding="utf-8-sig", newline="") as f:
        if list(csv.DictReader(f)) != expected:
            raise ValueError("Import table differs from source files or request")
    for row in expected:
        print(row["SegmentId"], row["Seconds"], row["PeakDBFS"], row["RmsDBFS"], row["HeadMs"], row["TailMs"])
    print("Verified", len(sources), "source WAVs. Listening, import and cooked playback are separate.")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--build", action="store_true", help="regenerate sources and import table")
    parser.add_argument("--raw", type=Path, default=RAW)
    parser.add_argument("--retakes", type=Path, help="replace the two town conversation takes (0001, 0007)")
    args = parser.parse_args()
    if args.build:
        build(args.raw, args.retakes)
    check()
