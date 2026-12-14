import tempfile
import unittest
from pathlib import Path
from hud_profile_evidence import read_profile, profile_candidates, collect_profiles, collect_reticule
from test_reticule_preview import movie, bars

SAMPLE = '<GamerProfile><ProfileSpecificGameProfile HelpCrosshair="1" MapIndicatorEnabled="0" MinimapOpacity="0.5" HudIndicatorsEnabled="0" InteractionHUDFeedbacksEnabled="1" Private="do not export"/></GamerProfile>'


class HudProfileEvidenceTests(unittest.TestCase):
    def test_only_known_settings_and_encodings(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "GamerProfile.xml"
            for encoding in ("utf-8", "utf-16"):
                path.write_text(SAMPLE, encoding=encoding)
                result = read_profile(path)
                self.assertEqual(result, dict(HelpCrosshair="1", MapIndicatorEnabled="0",
                    MinimapOpacity="0.5", HudIndicatorsEnabled="0", InteractionHUDFeedbacksEnabled="1"))
            path.write_text(SAMPLE.replace('HelpCrosshair="1"', 'HelpCrosshair="unexpected"'))
            self.assertEqual(read_profile(path)["HelpCrosshair"], "unrecognized")
            path.write_text("<!DOCTYPE a [<!ENTITY x 'test'>]>" + SAMPLE)
            self.assertEqual(collect_profiles([path])[0]["status"], "unreadable")

    def test_ambiguous_profiles_not_hidden(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            for name in ("one", "two"):
                p = root / name
                p.mkdir()
                (p / "GamerProfile.xml").write_text(SAMPLE)
            rows = collect_profiles(profile_candidates(root))
            self.assertEqual([r["candidate"] for r in rows], [1, 2])
            self.assertNotIn("one", repr(rows))
            self.assertNotIn("two", repr(rows))

    def test_independent_feu_inventory(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "h_reticule.feu"
            raw = movie(bars())
            p.write_bytes(raw)
            result = collect_reticule(movie=p)
            self.assertEqual(result["status"], "inventoried")
            self.assertEqual(result["variants"]["unpacked"]["matching_placements"], 4)
            self.assertFalse(result["binding_verified"])
            self.assertEqual(p.read_bytes(), raw)
            self.assertEqual(collect_reticule(data_dir=Path(d)/"missing")["status"], "data_directory_missing")
            p.write_bytes(b"bad")
            self.assertEqual(collect_reticule(movie=p)["status"], "inventory_incomplete")


if __name__ == "__main__":
    unittest.main()
