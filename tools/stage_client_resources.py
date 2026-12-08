"""Only runtime assets may enter a public client release."""
from pathlib import Path
import shutil
import sys

source, target = map(Path, sys.argv[1:])
extensions = {
    "fonts": {".ttf", ".otf"},
    "lang": {".lang"},
    "textures": {".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp"},
    "sfx": {".wav", ".ogg", ".mp3"},
    "icons": {".png", ".ico", ".icns"},
    "minigame": {".png", ".jpg", ".jpeg", ".gif", ".webp"},
    "shaders/bin": {".spv"},
}
public_text = {"fonts/LICENSE.txt", "fonts/OFL.txt", "textures/emoji.txt", "textures/emoji_names.txt"}
for directory, allowed in extensions.items():
    for asset in (source / directory).rglob("*"):
        if asset.is_symlink() or not asset.is_file():
            continue
        if asset.suffix.lower() not in allowed and asset.relative_to(source).as_posix() not in public_text:
            continue
        destination = target / asset.relative_to(source)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(asset, destination)

for name in ("player.html", "music-player.html", "music-player.mjs", "radar-auto-detect.js", "WebView2-LICENSE.txt", "WebView2Loader.dll"):
    destination = target / "webview" / name
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / "webview" / name, destination)
