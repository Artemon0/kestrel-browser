import shutil
import subprocess
import sys
from pathlib import Path


SOURCE_EXTENSIONS = {
    ".c",
    ".cc",
    ".cpp",
    ".cxx",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
    ".m",
    ".mm",
}


def main() -> int:
    repository_root = Path(__file__).resolve().parent.parent
    source_directory = repository_root / "src"
    clang_format = shutil.which("clang-format")

    if clang_format is None:
        print("Error: clang-format was not found on PATH.", file=sys.stderr)
        return 1

    if not source_directory.is_dir():
        print(f"Error: source directory does not exist: {source_directory}", file=sys.stderr)
        return 1

    source_files = sorted(
        path
        for path in source_directory.rglob("*")
        if path.is_file() and path.suffix.lower() in SOURCE_EXTENSIONS
    )

    for source_file in source_files:
        subprocess.run([clang_format, "-i", str(source_file)], check=True)

    print(f"Formatted {len(source_files)} source files in {source_directory}.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())