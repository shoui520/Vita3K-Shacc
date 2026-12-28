import hashlib
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("setup_shacc", Path(__file__).resolve().parents[1] / "setup-shacc.py")
setup = importlib.util.module_from_spec(spec)
spec.loader.exec_module(setup)


class SetupTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.cache = Path(directory.name)
        pups = patch.dict(setup.PUPS, {"test": ("image", 4, hashlib.sha256(b"good").hexdigest())})
        pups.start()
        self.addCleanup(pups.stop)

    def test_download_and_offline_reuse(self):
        def download(command, check):
            Path(command[command.index("--output") + 1]).write_bytes(b"good")

        with patch.object(setup.subprocess, "run", side_effect=download) as run:
            path = setup.fetch(self.cache, "test", False)
            self.assertEqual(setup.fetch(self.cache, "test", True), path)
            run.assert_called_once()
            path.write_bytes(b"evil")
            with self.assertRaises(ValueError):
                setup.fetch(self.cache, "test", True)
            run.assert_called_once()
            setup.fetch(self.cache, "test", False)
            self.assertEqual(path.read_bytes(), b"good")

    def test_bad_download_never_published(self):
        def download(command, check):
            Path(command[command.index("--output") + 1]).write_bytes(b"evil")

        with patch.object(setup.subprocess, "run", side_effect=download):
            with self.assertRaises(ValueError):
                setup.fetch(self.cache, "test", False)
        self.assertEqual(list(self.cache.iterdir()), [])
