"""Assembly must gate artwork against the actual bundled helper's CLI capability."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import unittest
from unittest import mock

LAUNCHER = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(LAUNCHER))
spec = importlib.util.spec_from_file_location('atlas_assemble', LAUNCHER / 'assemble.py')
assemble = importlib.util.module_from_spec(spec)
spec.loader.exec_module(assemble)


class ArtworkCapabilities(unittest.TestCase):
    def test_preserved_old_mm8_is_not_treated_as_pack_capable(self):
        helpers = {'MM6': Path('/mm6'), 'MM8': Path('/old-mm8'), 'OpenEnroth': Path('/upstream')}
        with mock.patch.object(assemble.subprocess, 'run', side_effect=[
            subprocess.CompletedProcess([], 0, '--world-texture-scale INT', ''),
            subprocess.CompletedProcess([], 0, '--data-path PATH\n--headless', ''),
        ]) as run:
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': ['mm6'], 'sprites': [], 'ui': []})
        self.assertEqual([call.args[0][-1] for call in run.call_args_list], ['--help', '--help'])

    def test_new_mm8_and_failed_or_stalled_help(self):
        helpers = {'MM8': Path('/new-mm8')}
        with mock.patch.object(assemble.subprocess, 'run', return_value=
                               subprocess.CompletedProcess([], 0, '--world-texture-scale INT\n--sprite-scale INT', '')):
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': ['mm8'], 'sprites': ['mm8'], 'ui': []})
        with mock.patch.object(assemble.subprocess, 'run', return_value=
                               subprocess.CompletedProcess([], 0, '--world-texture-scale INT', '')):
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': [], 'sprites': [], 'ui': []})
        with mock.patch.object(assemble.subprocess, 'run', return_value=
                               subprocess.CompletedProcess([], 2, '--world-texture-scale INT', 'refused')):
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': [], 'sprites': [], 'ui': []})
        with mock.patch.object(assemble.subprocess, 'run', side_effect=subprocess.TimeoutExpired('helper', 5)):
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': [], 'sprites': [], 'ui': []})
        with mock.patch.object(assemble.subprocess, 'run', side_effect=OSError('missing executable')):
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': [], 'sprites': [], 'ui': []})

    def test_ui_needs_render_scale_and_title_appropriate_sprite_capability(self):
        helpers = {'MM7': Path('/mm7'), 'MM8': Path('/mm8')}
        with mock.patch.object(assemble.subprocess, 'run', side_effect=[
            subprocess.CompletedProcess([], 0, '--world-texture-scale INT --render-scale INT', ''),
            subprocess.CompletedProcess([], 0, '--world-texture-scale INT --render-scale INT', ''),
        ]):
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': ['mm7'], 'sprites': [], 'ui': ['mm7']})
        with mock.patch.object(assemble.subprocess, 'run', return_value=
                               subprocess.CompletedProcess([], 0, '--world-texture-scale INT --sprite-scale INT --render-scale INT', '')):
            self.assertEqual(assemble.artwork_capabilities({'MM8': Path('/mm8')}),
                             {'world': ['mm8'], 'sprites': ['mm8'], 'ui': ['mm8']})


if __name__ == '__main__':
    unittest.main()
