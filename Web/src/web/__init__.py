import os
import shutil
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.parse import quote

import uvicorn
from fastapi import FastAPI, HTTPException, UploadFile
from fastapi.responses import FileResponse, Response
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
    openapi_tags=[
        {"name": "Songs", "description": "Browse, upload, and delete local MP3 songs."}
    ],
)
app.mount("/v1/music", StaticFiles(directory=MUSIC_DIR), name="music")
STATIC_DIR = Path(__file__).resolve().parent / "static"
app.mount("/static", StaticFiles(directory=STATIC_DIR), name="static")


@app.get("/", include_in_schema=False)
def index() -> FileResponse:
    return FileResponse(STATIC_DIR / "index.html")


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


@app.post("/v1/api/songs", tags=["Songs"], response_model=Song, status_code=201)
def upload_song(file: UploadFile) -> Song:
    name = file.filename or ""
    if (
        not name
        or "/" in name
        or "\\" in name
        or "\x00" in name
        or Path(name).suffix.lower() != ".mp3"
    ):
        raise HTTPException(400, "Choose an MP3 file with a valid filename.")

    destination = MUSIC_DIR / name
    with NamedTemporaryFile(dir=MUSIC_DIR, suffix=".tmp") as temporary:
        shutil.copyfileobj(file.file, temporary)
        temporary.flush()
        duration = read_duration(Path(temporary.name))
        if duration is None:
            raise HTTPException(422, "The file is not a readable MP3.")
        try:
            # Publish the validated file atomically without replacing an existing song.
            os.link(temporary.name, destination)
        except FileExistsError:
            raise HTTPException(
                409, "A song with this filename already exists."
            ) from None

    return Song(name=name, url=f"/v1/music/{quote(name, safe='')}", duration=duration)


@app.delete("/v1/api/songs/{name:path}", tags=["Songs"], status_code=204)
def delete_song(name: str) -> Response:
    if (
        not name
        or "/" in name
        or "\\" in name
        or "\x00" in name
        or Path(name).suffix.lower() != ".mp3"
    ):
        raise HTTPException(400, "Choose an MP3 file with a valid filename.")

    song = MUSIC_DIR / name
    if not song.resolve().is_relative_to(MUSIC_DIR) or not song.is_file():
        raise HTTPException(404, "Song not found.")
    try:
        song.unlink()
    except FileNotFoundError:
        raise HTTPException(404, "Song not found.") from None
    return Response(status_code=204)


def main() -> None:
    uvicorn.run("web:app", host="0.0.0.0", port=8000)


if __name__ == "__main__":
    main()
