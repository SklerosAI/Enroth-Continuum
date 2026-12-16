"""Assembly uses actual helper help tables, including OpenEnroth's deliberate help exit1."""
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
EMPTY = {'world': [], 'sprites': [], 'ui': []}


def help_result(title, folder, options=(), code=1):
    executable = folder / 'Contents/MacOS' / title
    text = f'Usage: {executable} [OPTIONS] [SUBCOMMAND]\n\nOptions:\n'
    text += '  --game GAME                 Selected title only.\n'
    text += ''.join(f'  {option} INT:{{1,2,4,8}}\n                              Session-only artwork scale.\n' for option in options)
    text += '  -h,--help                   Print help and exit.\n\nSubcommands:\n  play                        Play provided traces.\n'
    return subprocess.CompletedProcess([], code, text, '')


class ArtworkCapabilities(unittest.TestCase):
    def test_actual_help_exit_one_keeps_legacy_titles_and_rejects_old_mm8(self):
        helpers = {title: Path('/' + title.lower()) for title in ['MM6', 'MM7', 'MM8', 'OpenEnroth']}
        with mock.patch.object(assemble.subprocess, 'run', side_effect=[
            help_result('MM6', helpers['MM6'], ['--world-texture-scale']),
            help_result('MM7', helpers['MM7'], ['--world-texture-scale']),
            help_result('MM8', helpers['MM8']),
        ]) as run:
            self.assertEqual(assemble.artwork_capabilities(helpers), {'world': ['mm6', 'mm7'], 'sprites': [], 'ui': []})
        self.assertEqual([call.args[0][-1] for call in run.call_args_list], ['--help'] * 3)

    def test_new_mm8_needs_world_and_sprite_options_with_clean_help_exit_zero_or_one(self):
        folder = Path('/new-mm8')
        for code in [0, 1]:
            with self.subTest(code=code), mock.patch.object(assemble.subprocess, 'run', return_value=
                    help_result('MM8', folder, ['--world-texture-scale', '--sprite-scale'], code)):
                self.assertEqual(assemble.artwork_capabilities({'MM8': folder}), {'world': ['mm8'], 'sprites': ['mm8'], 'ui': []})
        with mock.patch.object(assemble.subprocess, 'run', return_value=help_result('MM8', folder, ['--world-texture-scale'])):
            self.assertEqual(assemble.artwork_capabilities({'MM8': folder}), EMPTY)

    def test_ui_requires_render_option_and_title_appropriate_sprite_option(self):
        folders = {'MM7': Path('/mm7'), 'MM8': Path('/mm8')}
        with mock.patch.object(assemble.subprocess, 'run', side_effect=[
            help_result(title, folder, ['--world-texture-scale', '--render-scale']) for title, folder in folders.items()
        ]):
            self.assertEqual(assemble.artwork_capabilities(folders), {'world': ['mm7'], 'sprites': [], 'ui': ['mm7']})
        with mock.patch.object(assemble.subprocess, 'run', return_value=
                help_result('MM8', folders['MM8'], ['--world-texture-scale', '--sprite-scale', '--render-scale'])):
            self.assertEqual(assemble.artwork_capabilities({'MM8': folders['MM8']}), {'world': ['mm8'], 'sprites': ['mm8'], 'ui': ['mm8']})

    def test_errors_foreign_help_partial_flag_strings_and_timeouts_never_advertise(self):
        folder = Path('/mm8')
        good = help_result('MM8', folder, ['--world-texture-scale', '--sprite-scale'])
        bad = [subprocess.CompletedProcess([], 2, good.stdout, ''),
               subprocess.CompletedProcess([], 1, good.stdout, 'unrecognized option\n'),
               subprocess.CompletedProcess([], 1, '--world-texture-scale INT\n--sprite-scale INT', ''),
               help_result('MM8', Path('/foreign'), ['--world-texture-scale', '--sprite-scale']),
               subprocess.CompletedProcess([], 1, good.stdout.replace('  --sprite-scale INT', '  --sprite-scale-extra INT'), ''),
               subprocess.CompletedProcess([], 1, good.stdout.replace('  --sprite-scale INT', '  See --sprite-scale INT'), '')]
        for result in bad:
            with self.subTest(output=result.stdout), mock.patch.object(assemble.subprocess, 'run', return_value=result):
                self.assertEqual(assemble.artwork_capabilities({'MM8': folder}), EMPTY)
        for error in [OSError('missing executable'), subprocess.TimeoutExpired('helper', 5),
                      subprocess.TimeoutExpired('helper', 5, output=good.stdout.encode())]:
            with self.subTest(error=error), mock.patch.object(assemble.subprocess, 'run', side_effect=error):
                self.assertEqual(assemble.artwork_capabilities({'MM8': folder}), EMPTY)


if __name__ == '__main__':
    unittest.main()
