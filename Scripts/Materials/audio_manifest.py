"""Shared PCM and import-table handling for B13.

SourceListening reflects a manually recorded result in spec/evidence/evidence.md.
Only the importer may set ValidatedSoundRevision after a pass. Checking metadata
does not certify listening, licensing, UE import or packaged playback.
"""
from array import array
import csv
from pathlib import Path
import sys
import tempfile
import wave

RATE = 48000
MANUAL = {"SourceListening", "ValidatedSoundRevision"}


def read_pcm(path):
    with wave.open(str(path), "rb") as f:
        if (f.getnchannels(), f.getframerate(), f.getsampwidth(), f.getcomptype()) != (1, RATE, 2, "NONE"):
            raise ValueError(f"{path.name}: expected PCM16, 48 kHz, mono")
        data = array("h", f.readframes(f.getnframes()))
        if sys.byteorder != "little":
            data.byteswap()
        if not data or len(data) != f.getnframes():
            raise ValueError(f"{path.name}: incomplete PCM")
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


def table(manifest, sources, *, rebuilding=False):
    """Check all rows before any writes. Carry reviews only across identical cues."""
    rows = {row["CueId"]: {k: str(v) for k, v in row.items()} for _, _, row in sources}
    if len(rows) != len(sources) or not rows:
        raise ValueError("Empty or duplicate cue list")
    if rebuilding and not manifest.exists():
        return list(rows.values())
    with manifest.open(encoding="utf-8-sig", newline="") as f:
        reader = csv.DictReader(f, strict=True)
        if reader.fieldnames != list(next(iter(rows.values()))):
            raise ValueError(f"{manifest}: unexpected columns")
        existing = list(reader)
    if len(existing) != len(rows) or {item["CueId"] for item in existing} != rows.keys():
        raise ValueError(f"{manifest}: missing, extra or repeated cue")
    for item in existing:
        cue = item["CueId"]
        expected = rows[cue]
        state, revision = item["SourceListening"], item["ValidatedSoundRevision"]
        if (None in item or None in item.values() or state not in ("NotRun", "Passed", "Failed")
                or (revision and (state != "Passed" or revision != expected["AudioRevision"]))):
            raise ValueError(f"{cue}: invalid row or listening revision")
        if not rebuilding or state != "NotRun":
            if any(item[key] != expected[key] for key in expected.keys() - MANUAL):
                raise ValueError(f"{cue}: source or binding differs from the import table")
        expected.update(SourceListening=state, ValidatedSoundRevision=revision)
    return list(rows.values())


def check_sources(directory, manifest, sources):
    actual = {p for p in directory.rglob("*") if p.is_file() and p.suffix.lower() == ".wav"}
    if {p for p, _, _ in sources} != actual:
        raise ValueError("Missing or orphaned WAV")
    return table(manifest, sources)


def publish(manifest, sources):
    rows = table(manifest, sources, rebuilding=True)
    changed = []
    for (path, data, _), row in zip(sources, rows):
        # Equal levels and duration do not imply equal PCM. Never reuse a prior
        # review on a different take or overwrite a reviewed take in place.
        if not path.is_file() or read_pcm(path) != data:
            if row["SourceListening"] != "NotRun":
                raise ValueError(f"{path.name}: reviewed take changed, prepare a new revision separately")
            changed.append((path, data))
    for path, data in changed:
        path.parent.mkdir(parents=True, exist_ok=True)
        write_pcm(path, data)
    manifest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", encoding="utf-8", newline="", dir=manifest.parent, delete=False) as f:
        pending = Path(f.name)
        writer = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    pending.replace(manifest)
