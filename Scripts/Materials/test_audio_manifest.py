"""B13 import table fixtures. No rendering, listening, UE or source assets required."""
import csv
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import audio_manifest as catalog
import prepare_world_sfx as sfx


class ImportTableTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        self.manifest = self.directory / "cues.csv"
        self.sources = []
        for cue in ("first", "second"):
            path = self.directory / cue
            path.touch()
            row = dict(CueId=cue, AudioRevision=3, Frames=8, Provenance="fixture.md",
                       Attribution="fixture", SourceListening="NotRun", ValidatedSoundRevision="")
            # A token models PCM identity. Never create a sound file.
            self.sources.append((path, "unchanged", row))
        self.save()

    def save(self, **changes):
        with self.manifest.open("w", encoding="utf-8", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=self.sources[0][2], lineterminator="\n")
            writer.writeheader()
            writer.writerow(self.sources[0][2])
            writer.writerow(dict(self.sources[1][2], **changes))

    def test_review_survives_identical_rebuild(self):
        for status, revision in (("NotRun", ""), ("Failed", ""), ("Passed", ""), ("Passed", "3")):
            with self.subTest(status=status, revision=revision):
                self.save(SourceListening=status, ValidatedSoundRevision=revision)
                before = self.manifest.read_bytes()
                with patch.object(catalog, "read_pcm", return_value="unchanged"), \
                        patch.object(catalog, "write_pcm") as write:
                    catalog.publish(self.manifest, self.sources)
                    write.assert_not_called()
                self.assertEqual(before, self.manifest.read_bytes())
                self.assertEqual(catalog.table(self.manifest, self.sources)[1]["SourceListening"], status)

    def test_changed_reviewed_pcm_stops_entire_batch(self):
        for status in ("Passed", "Failed"):
            self.save(SourceListening=status)
            before = self.manifest.read_bytes()
            with patch.object(catalog, "read_pcm", return_value="different"), \
                    patch.object(catalog, "write_pcm") as write:
                with self.assertRaisesRegex(ValueError, "reviewed take"):
                    catalog.publish(self.manifest, self.sources)
                write.assert_not_called()
            self.assertEqual(before, self.manifest.read_bytes())

    def test_reject_bad_metadata(self):
        for changes in (dict(SourceListening="unknown"), dict(ValidatedSoundRevision="3"),
                        dict(SourceListening="Passed", ValidatedSoundRevision="2"),
                        dict(SourceListening="Failed", ValidatedSoundRevision="3"),
                        dict(Frames=9), dict(CueId="first"), dict(Attribution=""), dict(Provenance="")):
            with self.subTest(changes=changes):
                self.save(**changes)
                with self.assertRaises(ValueError):
                    catalog.table(self.manifest, self.sources)
        self.save(SourceListening="Passed", Frames=9)
        with self.assertRaises(ValueError):
            catalog.table(self.manifest, self.sources, rebuilding=True)

    def test_isolated_output_owns_its_table(self):
        official = sfx.manifest_for(sfx.OUT, None)
        self.assertEqual(sfx.manifest_for(self.directory, None), self.directory / official.name)
        self.assertEqual(sfx.manifest_for(self.directory, self.manifest), self.manifest)
        with self.assertRaises(ValueError):
            sfx.manifest_for(self.directory, official)
        with self.assertRaises(ValueError):
            sfx.manifest_for(sfx.OUT, self.manifest)


if __name__ == "__main__":
    unittest.main()
