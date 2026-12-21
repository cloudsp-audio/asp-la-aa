"""Packs the built plugins, the manual and the licences into one download in dist/.

Run after a Release build: python scripts/package.py
"""

import platform
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEVICE = ROOT / "plugins/devices/la-aa"
BUILT = ROOT / "build/plugins/devices/la-aa/la_aa_plugin_artefacts/Release"
NAME = "ASP LA-AA"
MANUAL = DEVICE / "manual" / f"{NAME} Manual.pdf"
VERSION = (DEVICE / "VERSION.txt").read_text(encoding="utf-8").strip()
SYSTEM = platform.system()
LABEL = {"Windows": "Windows-x64", "Darwin": "macOS-universal", "Linux": "Linux-x64"}[SYSTEM]

FOLDERS = {
    "Windows": ("C:\\Program Files\\Common Files\\VST3", "C:\\Program Files\\Common Files\\CLAP"),
    "Darwin": ("~/Library/Audio/Plug-Ins/VST3", "~/Library/Audio/Plug-Ins/CLAP"),
    "Linux": ("~/.vst3", "~/.clap"),
}[SYSTEM]

INSTALL = f"""{NAME} {VERSION}

Close your DAW, then copy:

  VST3/{NAME}.vst3   to   {FOLDERS[0]}
  CLAP/{NAME}.clap   to   {FOLDERS[1]}

You only need the format your DAW uses. Start the DAW and scan for new plugins.
"""

MAC_NOTE = f"""
macOS marks downloaded plugins as coming from an unidentified developer.
After copying, run these once in Terminal:

  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"{NAME}.vst3"
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/"{NAME}.clap"
"""


def copy(source, target):
    if source.is_dir():
        shutil.copytree(source, target, symlinks=True)
    else:
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)


def sign(bundle):
    subprocess.run(["codesign", "--force", "--deep", "--sign", "-", str(bundle)], check=True)
    subprocess.run(["codesign", "--verify", "--deep", "--strict", str(bundle)], check=True)


def main():
    dist = ROOT / "dist"
    shutil.rmtree(dist, ignore_errors=True)
    folder = dist / f"{NAME.replace(' ', '-')}-{VERSION}-{LABEL}"

    vst3 = folder / "VST3" / f"{NAME}.vst3"
    clap = folder / "CLAP" / f"{NAME}.clap"
    copy(BUILT / "VST3" / vst3.name, vst3)
    copy(BUILT / "CLAP" / clap.name, clap)
    # The plugin's Manual menu item looks here.
    copy(MANUAL, vst3 / "Contents/Resources" / MANUAL.name)
    if clap.is_dir():
        copy(MANUAL, clap / "Contents/Resources" / MANUAL.name)
    copy(MANUAL, folder / MANUAL.name)
    for name in ("LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md"):
        copy(ROOT / name, folder / name)
    text = INSTALL + (MAC_NOTE if SYSTEM == "Darwin" else "")
    (folder / "INSTALL.txt").write_text(text, encoding="utf-8")

    if SYSTEM == "Darwin":
        # A signature only covers the finished bundle, so signing comes last.
        # ditto keeps the executable bits and links that a plain zip loses.
        sign(vst3)
        sign(clap)
        archive = f"{folder}.zip"
        subprocess.run(["ditto", "-c", "-k", "--keepParent", str(folder), archive], check=True)
    else:
        kind = "zip" if SYSTEM == "Windows" else "gztar"
        archive = shutil.make_archive(str(folder), kind, dist, folder.name)
    shutil.rmtree(folder)
    print(f"PACKAGED {archive}")


if __name__ == "__main__":
    main()
