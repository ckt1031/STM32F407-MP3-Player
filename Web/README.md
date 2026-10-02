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

- `GET /v1/api/songs`: sorted JSON list of local MP3 filenames and relative URLs.
- `GET /v1/music/song.mp3`: serves the file for playback or download, including
  HTTP byte-range requests for seeking. Missing files return 404.
- `GET /docs`: interactive API documentation.

Example song list:

```json
[
  {"name": "song.mp3", "url": "/v1/music/song.mp3"},
  {"name": "My Song.mp3", "url": "/v1/music/My%20Song.mp3"}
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
curl -o song.mp3 http://localhost:8000/v1/music/song.mp3
```
