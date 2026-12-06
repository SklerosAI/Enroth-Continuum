"""Campaign packaging rejects incomplete local art without using proprietary images."""

import base64
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

LAUNCHER = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(LAUNCHER))
spec = importlib.util.spec_from_file_location("atlas_assemble", LAUNCHER / "assemble.py")
assemble = importlib.util.module_from_spec(spec)
spec.loader.exec_module(assemble)
PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jKvAAAAAASUVORK5CYII=")


class CampaignArtworkTests(unittest.TestCase):
    def test_local_art_is_optional_but_a_supplied_set_must_be_complete(self):
        self.assertEqual(assemble.campaign_artwork_sources(None), {})
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "mm6.png").write_bytes(PNG)
            with self.assertRaisesRegex(ValueError, "mm7.png"):
                assemble.campaign_artwork_sources(root)
            for title in ("mm7", "mm8"):
                (root / f"{title}.png").write_bytes(PNG)
            self.assertEqual(set(assemble.campaign_artwork_sources(root)), {"mm6", "mm7", "mm8"})

    def test_bad_or_linked_files_are_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for title in ("mm6", "mm7", "mm8"):
                (root / f"{title}.png").write_bytes(PNG)
            (root / "mm8.png").write_bytes(b"invalid")
            with self.assertRaisesRegex(ValueError, "must be PNG"):
                assemble.campaign_artwork_sources(root)
            (root / "mm8.png").unlink()
            (root / "mm8.png").symlink_to(root / "mm6.png")
            with self.assertRaisesRegex(ValueError, "linked"):
                assemble.campaign_artwork_sources(root)


if __name__ == "__main__":
    unittest.main()
