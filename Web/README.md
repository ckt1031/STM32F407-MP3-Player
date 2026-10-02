# Music server

FastAPI server managed with uv. Place MP3 files directly in `Web/music/`.
Song files are ignored by Git.

From the repository root:

```bash
cd Web
uv sync
uv run web
```

The server listens on port 8000 on all network interfaces. Other devices on
the same network can use `http://<computer-lan-ip>:8000`.

- `GET /`: light-mode Bootstrap music library with uploads, durations, downloads,
  and deletion with confirmation.
  Bootstrap CSS loads from a CDN and needs an internet connection.
- `GET /v1/api/songs`: sorted JSON list of local MP3 filenames, relative URLs,
  and durations in seconds. The response uses the Pydantic `Song` schema in
  OpenAPI. Duration is `null` for unreadable or invalid MP3 files.
- `POST /v1/api/songs`: upload one MP3 as multipart field `file`; returns the
  `Song` schema with status 201. Invalid filenames return 400, unreadable MP3s
  return 422, and existing filenames return 409 without overwriting them.
  The page supports multiple songs by uploading each file separately.
- `GET /v1/music/song.mp3`: serves the file for playback or download, including
  HTTP byte-range requests for seeking. Missing files return 404.
- `GET /docs`: interactive API documentation.
- `DELETE /v1/api/songs/<filename>`: permanently removes the MP3 and returns 204
  with no body. Invalid filenames return 400; missing files return 404.
  URL-encode filenames that contain spaces or special characters.

Example song list:

```json
[
  {"name": "song.mp3", "url": "/v1/music/song.mp3", "duration": 183.5},
  {"name": "My Song.mp3", "url": "/v1/music/My%20Song.mp3", "duration": 240.0}
]
```

The list is refreshed on each request and includes only MP3 files directly
inside the directory. The `/v1/music/` route serves files from this directory,
so keep only public music files there.

To use another local directory:

```bash
MUSIC_DIR=/absolute/path/to/songs uv run web
```

For development with automatic reload:

```bash
uv run uvicorn web:app --host 0.0.0.0 --port 8000 --reload
```

Quick checks:

```bash
curl http://localhost:8000/v1/api/songs
curl -F 'file=@song.mp3' http://localhost:8000/v1/api/songs
curl -o song.mp3 http://localhost:8000/v1/music/song.mp3
curl -X DELETE http://localhost:8000/v1/api/songs/song.mp3
```
