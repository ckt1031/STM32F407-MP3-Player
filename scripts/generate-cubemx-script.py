from pathlib import Path


PROJECT_DIR = Path(__file__).resolve().parent.parent
PROJECT_FILE = PROJECT_DIR / "ELEC3300-Project.ioc"
OUTPUT_FILE = PROJECT_DIR / "cube32-script.txt"


def main() -> None:
    # CubeMX accepts a quoted native path on both Windows and macOS.
    commands = (
        f'config load "{PROJECT_FILE}"',
        "project name ELEC3300-Project",
        'project toolchain "CMake"',
        "project generate",
        "exit",
    )
    with OUTPUT_FILE.open("w", encoding="utf-8", newline="\n") as script_file:
        script_file.write("\n".join(commands) + "\n")
    print(f"Generated {OUTPUT_FILE}")


if __name__ == "__main__":
    main()
