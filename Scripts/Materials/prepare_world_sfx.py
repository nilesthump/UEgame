"""Render the requested CC0 world cues from the B13 source archive layout."""

import argparse
import csv
import math
import subprocess
import sys
import wave
from array import array
from collections import defaultdict
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
PROVENANCE = ROOT / "Assets/Provenance/Audio"
RATE = 48000
LOOP_OVERLAP = {
    "SFX_ProjectileFlight": 0.11,
    "SFX_Fire": 0.10,
    "SFX_Rain": 0.40,
    "SFX_ForestBed": 0.30,
    "SFX_TownBed": 0.30,
}
AMBIENCE = {"SFX_Rain", "SFX_ForestBed", "SFX_TownBed"}
LEVEL_LIMITS_DBFS = {
    "SFX_Jump": (-12, -27.4),
    "SFX_Cast": (-13, -28.7),
    "SFX_ProjectileFlight": (-19, -31.4),
}


def decode_layer(ffmpeg, incoming, layer):
    directory = incoming / layer["Source"] / "Audio"
    source = (directory if directory.is_dir() else incoming) / layer["Input"]
    command = [ffmpeg, "-v", "error", "-nostdin", "-ss", layer["Start"], "-i", str(source)]
    if layer["Duration"]:
        command.extend(["-t", layer["Duration"]])
    filters = "highpass=f={HighPassHz},lowpass=f={LowPassHz}".format(**layer)
    if layer["FadeInSeconds"]:
        filters += f",afade=t=in:st=0:d={layer['FadeInSeconds']}:curve=qsin"
    if layer["FadeOutSeconds"]:
        fade = float(layer["FadeOutSeconds"])
        start = float(layer["Duration"]) - fade
        filters += f",afade=t=out:st={start:.6f}:d={fade}:curve=hsin"
    command.extend(["-af", filters, "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"])
    samples = array("f")
    samples.frombytes(subprocess.run(command, check=True, stdout=subprocess.PIPE).stdout)
    if sys.byteorder != "little":
        samples.byteswap()
    if not samples or not all(map(math.isfinite, samples)):
        raise ValueError(f"Empty or invalid source {source}")
    return samples


def prepare(cue, layers, ffmpeg, incoming):
    mixed = array("f")
    for layer in layers:
        samples = decode_layer(ffmpeg, incoming, layer)
        offset = round(float(layer["Offset"]) * RATE)
        needed = offset + len(samples) - len(mixed)
        if needed > 0:
            mixed.extend(array("f", [0]) * needed)
        gain = float(layer["Gain"])
        for index, sample in enumerate(samples, offset):
            mixed[index] += gain * sample

    overlap = round(LOOP_OVERLAP.get(cue, 0) * RATE)
    if overlap:
        if len(mixed) <= 2 * overlap:
            raise ValueError(f"Insufficient loop duration for {cue}")
        # Start after the crossfade region. The final mixed sample meets its
        # original next neighbour at frame zero on repeated playback.
        wrapped = mixed[overlap:-overlap]
        for index in range(overlap):
            angle = (math.pi / 2) * index / (overlap - 1)
            wrapped.append(mixed[-overlap + index] * math.cos(angle) + mixed[index] * math.sin(angle))
        mixed = wrapped
    else:
        threshold = max(map(abs, mixed)) * 0.004
        start = next(i for i, value in enumerate(mixed) if abs(value) > threshold)
        tail = next(i for i, value in enumerate(reversed(mixed)) if abs(value) > threshold)
        mixed = mixed[max(0, start - 96):min(len(mixed), len(mixed) - tail + 1680)]
        for index in range(min(48, len(mixed))):
            mixed[index] *= index / 48
        fade = min(len(mixed), 336)
        for index in range(fade):
            mixed[-1 - index] *= index / fade
    peak = max(map(abs, mixed))
    if peak < 1e-6:
        raise ValueError(f"Silent mix for {cue}")
    target_db = -18 if cue in AMBIENCE else (-14 if overlap else -8)
    scale = 10 ** (target_db / 20) / peak
    if cue in LEVEL_LIMITS_DBFS:
        peak_db, rms_db = LEVEL_LIMITS_DBFS[cue]
        rms = math.sqrt(sum(value * value for value in mixed) / len(mixed))
        scale = min(10 ** (peak_db / 20) / peak, 10 ** (rms_db / 20) / rms)
    factor = 32767 * scale
    return array("h", (round(sample * factor) for sample in mixed))


def write_cue(destination, cue, pcm):
    rms = math.sqrt(sum(sample * sample for sample in pcm) / len(pcm)) / 32768
    peak = max(map(abs, pcm)) / 32768
    seam = abs(pcm[0] - pcm[-1]) if cue in LOOP_OVERLAP else ""
    clips = sum(abs(sample) >= 32767 for sample in pcm)
    source = f"Assets/Audio/SFX/{cue}.wav"
    object_path = f"/Game/UEgame/Audio/SFX/{cue}"
    result = [cue, source, object_path, f"Content/UEgame/Audio/SFX/{cue}.uasset",
              "PCM_S16LE", RATE, 1, len(pcm), f"{len(pcm)/RATE:.6f}", str(cue in LOOP_OVERLAP).lower(),
              f"{20*math.log10(peak):.2f}", f"{20*math.log10(rms):.2f}", clips, seam]
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(str(destination / f"{cue}.wav"), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(pcm.tobytes())
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--incoming", type=Path, default=ROOT / "Assets/Incoming/B13")
    parser.add_argument("--output", type=Path, default=ROOT / "Assets/Audio/SFX")
    parser.add_argument("--manifest", type=Path, default=PROVENANCE / "SFX-0.1.0-import.csv")
    args = parser.parse_args()
    with (PROVENANCE / "SFX-0.1.0-layers.csv").open(encoding="utf-8", newline="") as source_file:
        groups = defaultdict(list)
        for layer in csv.DictReader(source_file):
            groups[layer["CueId"]].append(layer)
    args.output.mkdir(exist_ok=True, parents=True)
    rows = []
    for cue, layers in groups.items():
        samples = prepare(cue, layers, args.ffmpeg, args.incoming)
        rows.append(write_cue(args.output, cue, samples))
    with args.manifest.open("w", encoding="utf-8", newline="") as output:
        writer = csv.writer(output, lineterminator="\n")
        writer.writerow(["CueId", "SourceFile", "ObjectPath", "ContentFile", "Format", "Hz", "Channels",
                         "Frames", "Seconds", "Loop", "PeakDBFS", "RmsDBFS", "ClippedSamples", "LoopJoinDeltaPCM"])
        writer.writerows(rows)


if __name__ == "__main__":
    main()
