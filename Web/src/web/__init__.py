import os
from pathlib import Path
from urllib.parse import quote

import uvicorn
from fastapi import FastAPI
from fastapi.staticfiles import StaticFiles
from mutagen import MutagenError
from mutagen.mp3 import MP3
from pydantic import BaseModel, Field


class Song(BaseModel):
    name: str = Field(description="MP3 filename.")
    url: str = Field(description="Relative URL for playback or download.")
    duration: float | None = Field(
        description="Duration in seconds, or null if the MP3 cannot be read.",
        ge=0,
    )


def read_duration(song: Path) -> float | None:
    try:
        info = MP3(song).info
        return info.length if info is not None else None
    except (MutagenError, OSError):
        return None


MUSIC_DIR = Path(
    os.environ.get("MUSIC_DIR", Path(__file__).resolve().parents[2] / "music")
).resolve()
MUSIC_DIR.mkdir(parents=True, exist_ok=True)

app = FastAPI(
    title="ELEC3300 Music Server",
    openapi_tags=[{"name": "Songs", "description": "Browse local MP3 songs."}],
)
app.mount("/v1/music", StaticFiles(directory=MUSIC_DIR), name="music")


@app.get("/v1/api/songs", tags=["Songs"], response_model=list[Song])
def list_songs() -> list[Song]:
    return [
        Song(
            name=song.name,
            url=f"/v1/music/{quote(song.name, safe='')}",
            duration=read_duration(song),
        )
        for song in sorted(MUSIC_DIR.iterdir(), key=lambda path: path.name.casefold())
        if song.is_file()
        and song.suffix.lower() == ".mp3"
        and song.resolve().is_relative_to(MUSIC_DIR)
    ]


def main() -> None:
    uvicorn.run("web:app", host="0.0.0.0", port=8000)


if __name__ == "__main__":
    main()
