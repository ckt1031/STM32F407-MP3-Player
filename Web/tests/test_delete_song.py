import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
from urllib.parse import quote

from fastapi.testclient import TestClient

from web import app


class DeleteSongTests(unittest.TestCase):
    def setUp(self) -> None:
        self.directory = TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name).resolve()
        self.music = self.root / "music"
        self.music.mkdir()
        override = patch("web.MUSIC_DIR", self.music)
        override.start()
        self.addCleanup(override.stop)
        self.client = TestClient(app)
        self.addCleanup(self.client.close)

    def test_delete_encoded_filename_and_refresh_list(self) -> None:
        name = "My song #1 中文.mp3"
        song = self.music / name
        song.write_bytes(b"test song")
        response = self.client.delete(f"/v1/api/songs/{quote(name, safe='')}")
        self.assertEqual(response.status_code, 204)
        self.assertEqual(response.content, b"")
        self.assertFalse(song.exists())
        self.assertEqual(self.client.get("/v1/api/songs").json(), [])
        self.assertEqual(
            self.client.delete(f"/v1/api/songs/{quote(name, safe='')}").status_code,
            404,
        )

    def test_invalid_paths_do_not_delete_other_files(self) -> None:
        outside = self.root / "outside.mp3"
        outside.write_bytes(b"keep")
        notes = self.music / "notes.txt"
        notes.write_text("keep")
        for name in ["../outside.mp3", "..\\outside.mp3", "notes.txt", "bad\x00.mp3"]:
            with self.subTest(name=name):
                response = self.client.delete(f"/v1/api/songs/{quote(name, safe='')}")
                self.assertEqual(response.status_code, 400)
        self.assertEqual(outside.read_bytes(), b"keep")
        self.assertEqual(notes.read_text(), "keep")

    def test_outside_symlink_and_directory_are_rejected(self) -> None:
        outside = self.root / "outside.mp3"
        outside.write_bytes(b"keep")
        link = self.music / "link.mp3"
        link.symlink_to(outside)
        (self.music / "directory.mp3").mkdir()
        for name in ["link.mp3", "directory.mp3", "missing.mp3"]:
            with self.subTest(name=name):
                self.assertEqual(
                    self.client.delete(f"/v1/api/songs/{name}").status_code, 404
                )
        self.assertTrue(link.is_symlink())
        self.assertEqual(outside.read_bytes(), b"keep")

    def test_openapi_delete_group_and_empty_response(self) -> None:
        schema = self.client.get("/openapi.json").json()
        operation = schema["paths"]["/v1/api/songs/{name}"]["delete"]
        self.assertEqual(operation["tags"], ["Songs"])
        self.assertNotIn("content", operation["responses"]["204"])
