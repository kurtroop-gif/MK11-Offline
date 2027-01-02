import importlib.util
from pathlib import Path
import subprocess
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


def load(name, public, private):
    path = ROOT / public
    if not path.is_file():
        path = ROOT / private
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gate = load('preflight', 'native/ota/preflight.py', 'standalone/native/ota/preflight.py')
log = load('changelog', 'build-support/changelog.py', 'standalone/publish/changelog.py')


class ReleaseWorkflow(unittest.TestCase):
    def test_fail_fast(self):
        for index in range(3):
            with self.subTest(index=index), patch.object(subprocess, 'run') as run:
                run.side_effect = [None] * index + [subprocess.CalledProcessError(1, 'test')]
                with self.assertRaises(subprocess.CalledProcessError):
                    gate.check(__file__)
                self.assertEqual(run.call_count, index + 1)
                self.assertTrue(all(c.kwargs['check'] for c in run.call_args_list))

    def test_release_body(self):
        notes = '### EN\n\n- Fix\n\n### RU\n\n- Исправление'
        history = '# Changelog\n\n## T1 · 2026-01-01\n\nOld\n'
        digest = 'a' * 64
        updated, body = log.render(history, 2, notes, digest)
        self.assertIn(notes, body)
        self.assertIn(digest, body)
        self.assertEqual(updated, history.replace('## T1', body + '\n\n## T1'))
        self.assertEqual(log.render(updated, 2, notes, digest), (updated, body))
        with self.assertRaises(ValueError):
            log.render(updated, 2, notes, 'b' * 64)
        with self.assertRaises(ValueError):
            log.render(history, 2, '### EN\n\n- Fix', digest)

    def test_semantic_release(self):
        self.assertEqual(log.ota_code('1.1.3'), 10103)
        self.assertLess(log.ota_code('1.9.99'), log.ota_code('1.10.0'))
        for bad in ('1.1', '1.1.100', '1.100.0', '1.01.3', 'v1.1.3'):
            with self.assertRaises(ValueError):
                log.ota_code(bad)
        args = ('### EN\n\n- Fix\n\n### RU\n\n- Исправление', 'a'*64)
        history = '# Changes\n\n## T67 · 2026-12-31\n\nOld\n'
        updated, body = log.render(history, '1.1.3', *args)
        self.assertTrue(body.startswith('## v1.1.3 · '))
        self.assertIn('## T67 · ', updated)
        self.assertEqual(log.render(updated, '1.1.3', *args), (updated, body))
        with self.assertRaises(ValueError):
            log.render(updated, '1.1.2', *args)
