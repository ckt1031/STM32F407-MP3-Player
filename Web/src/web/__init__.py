import os
from pathlib import Path
from urllib.parse import quote

import uvicorn
from fastapi import FastAPI
from fastapi.staticfiles import StaticFiles

MUSIC_DIR = Path(
    os.environ.get("MUSIC_DIR", Path(__file__).resolve().parents[2] / "music")
).resolve()
MUSIC_DIR.mkdir(parents=True, exist_ok=True)

app = FastAPI(title="ELEC3300 Music Server")
app.mount("/music", StaticFiles(directory=MUSIC_DIR), name="music")


@app.get("/api/songs")
def list_songs() -> list[dict[str, str]]:
    return [
        {"name": song.name, "url": f"/music/{quote(song.name, safe='')}"}
        for song in sorted(MUSIC_DIR.iterdir(), key=lambda path: path.name.casefold())
        if song.is_file()
        and song.suffix.lower() == ".mp3"
        and song.resolve().is_relative_to(MUSIC_DIR)
    ]


def main() -> None:
    uvicorn.run("web:app", host="0.0.0.0", port=8000)


if __name__ == "__main__":
    main()
