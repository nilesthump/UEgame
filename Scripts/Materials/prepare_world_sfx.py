"""Render the requested CC0 world cues from the B13 source archive layout."""

import argparse
import csv
import math
import subprocess
import sys
from array import array
from collections import defaultdict
from pathlib import Path

from audio_manifest import RATE, check_sources, publish, read_pcm


ROOT = Path(__file__).resolve().parents[2]
PROVENANCE = ROOT / "Assets/Provenance/Audio"
OUT = ROOT / "Assets/Audio/SFX"
# Source takes in this batch. Five originals and eleven cues revised twice.
REVISIONS = {
    "SFX_FootstepForest": 1, "SFX_Jump": 3, "SFX_Land": 3, "SFX_SwordSwing": 3,
    "SFX_Parry": 3, "SFX_Hit": 3, "SFX_Defeat": 3, "SFX_Cast": 3,
    "SFX_ProjectileFlight": 3, "SFX_WoodCut": 3, "SFX_TreeBreak": 3, "SFX_FallenImpact": 3,
    "SFX_Fire": 1, "SFX_Rain": 1, "SFX_ForestBed": 1, "SFX_TownBed": 1,
}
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


def describe(cue, layers, pcm):
    rms = math.sqrt(sum(sample * sample for sample in pcm) / len(pcm)) / 32768
    peak = max(map(abs, pcm)) / 32768
    seam = abs(pcm[0] - pcm[-1]) if cue in LOOP_OVERLAP else ""
    clips = sum(abs(sample) >= 32767 for sample in pcm)
    if not peak or clips:
        raise ValueError(f"{cue}: empty or clipped mix")
    sources = list(dict.fromkeys(layer["Source"] for layer in layers))
    if not sources or not all(sources):
        raise ValueError(f"{cue}: missing layer attribution")
    return dict(CueId=cue, SourceFile=f"Assets/Audio/SFX/{cue}.wav",
                ObjectPath=f"/Game/UEgame/Audio/SFX/{cue}", ContentFile=f"Content/UEgame/Audio/SFX/{cue}.uasset",
                Format="PCM_S16LE", Hz=RATE, Channels=1, Frames=len(pcm), Seconds=f"{len(pcm)/RATE:.6f}",
                Loop=str(cue in LOOP_OVERLAP).lower(), PeakDBFS=f"{20*math.log10(peak):.2f}",
                RmsDBFS=f"{20*math.log10(rms):.2f}", ClippedSamples=clips, LoopJoinDeltaPCM=seam,
                AudioRevision=REVISIONS[cue], SourceIds="|".join(sources),
                Provenance="Assets/Provenance/Audio/SFX-0.1.0.md", Attribution="CC0-1.0-NoCreditRequired",
                SourceListening="NotRun", ValidatedSoundRevision="")


def manifest_for(output, manifest):
    # An alternate render directory owns its own manifest. Do not allow
    # an alternate manifest to bypass existing reviews of the canonical WAVs.
    canonical = PROVENANCE / "SFX-0.1.0-import.csv"
    official = output.resolve() == OUT.resolve()
    if manifest is None:
        manifest = canonical if official else output / canonical.name
    if official != (manifest.resolve() == canonical.resolve()):
        raise ValueError("The canonical SFX directory and import table must be used together")
    return manifest


def layer_groups():
    if not (PROVENANCE / "SFX-0.1.0.md").is_file():
        raise ValueError("Missing SFX provenance")
    groups = defaultdict(list)
    with (PROVENANCE / "SFX-0.1.0-layers.csv").open(encoding="utf-8-sig", newline="") as source_file:
        for layer in csv.DictReader(source_file):
            groups[layer["CueId"]].append(layer)
    if groups.keys() != REVISIONS.keys():
        raise ValueError("Missing or unexpected SFX cue")
    return groups


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--incoming", type=Path, default=ROOT / "Assets/Incoming/B13")
    parser.add_argument("--output", type=Path, default=OUT, help="alternate renders default to a local import table")
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--check", action="store_true", help="read existing WAVs and table without rendering")
    args = parser.parse_args()
    manifest = manifest_for(args.output, args.manifest)
    sources = []
    for cue, layers in layer_groups().items():
        path = args.output / f"{cue}.wav"
        pcm = read_pcm(path) if args.check else prepare(cue, layers, args.ffmpeg, args.incoming)
        sources.append((path, pcm, describe(cue, layers, pcm)))
    if args.check:
        check_sources(args.output, manifest, sources)
        print("Verified", len(sources), "SFX WAVs. Listening, import and cooked playback are separate.")
    else:
        publish(manifest, sources)


if __name__ == "__main__":
    main()
