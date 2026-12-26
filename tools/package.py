"""Collects the mod from the built DLL and data/ into dist/Terrors of the Void, laid out as the game's Data folder, and zips it.

Stops when a part is missing, or when the DLL or the plugin is older than what it is made from.
"""
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "data"
DIST = ROOT / "dist"
OUT = DIST / "Terrors of the Void"
BUILT = ROOT / "build" / "release"
NAME = "TerrorsOfTheVoid"
LANGUAGES = ("Chinese", "English", "French", "German", "Italian", "Japanese", "Polish", "Russian", "Spanish")


def find_problems():
    needed = [DATA / f"{NAME}.esp", DATA / "Seq" / f"{NAME}.seq", BUILT / f"{NAME}.dll", BUILT / f"{NAME}.pdb"]
    needed += [DATA / "Strings" / f"{NAME}_{language}.{kind}" for language in LANGUAGES for kind in ("STRINGS", "DLSTRINGS", "ILSTRINGS")]
    needed += [DATA / "SKSE" / "Plugins" / NAME / "Translations" / f"{NAME}_{language}.txt" for language in ("ENGLISH", "RUSSIAN")]
    problems = [f"missing: {path.relative_to(ROOT)}" for path in needed if not path.is_file()]
    # Made from the game's files, so they are not in the repository.
    if not any((DATA / "Sound").rglob("*.wav")):
        problems.append("no sounds in data/Sound: run tools/make_sounds.py")
    if any(not (DATA / "textures" / NAME / f"{name}.dds").is_file() for name in ("draugr_armor", "draugr_arrow", "wisp_cloth")):
        problems.append("textures are missing: run tools/make_textures.py")
    if problems:
        return problems

    def newest(*paths):
        return max(paths, key=lambda path: path.stat().st_mtime)

    esp = ROOT / "tools" / "esp"
    for product, source, command in (
        (BUILT / f"{NAME}.dll", newest(*(ROOT / "src").glob("*.*")), "build.cmd"),
        (DATA / f"{NAME}.esp", newest(*esp.glob("*.cs"), esp / "placements.json"), "tools/esp/build.sh"),
    ):
        if source.stat().st_mtime > product.stat().st_mtime:
            problems.append(f"{product.relative_to(ROOT)} is older than {source.relative_to(ROOT)}: run {command}")
    return problems


def main():
    problems = find_problems()
    if problems:
        sys.exit("\n".join(problems))
    if OUT.exists():
        shutil.rmtree(OUT)
    shutil.copytree(DATA, OUT)
    plugins = OUT / "SKSE" / "Plugins"
    for kind in ("dll", "pdb"):  # Crash loggers read the PDB
        shutil.copy2(BUILT / f"{NAME}.{kind}", plugins)
    for name in ("COPYING.txt", "EXCEPTIONS.md"):
        shutil.copy2(ROOT / name, plugins / NAME)
    archive = shutil.make_archive(str(OUT), "zip", OUT)
    print(*sorted(str(path.relative_to(OUT)) for path in OUT.rglob("*") if path.is_file()), sep="\n")
    print(f"\n{archive}: {Path(archive).stat().st_size:,} bytes")


if __name__ == "__main__":
    main()
