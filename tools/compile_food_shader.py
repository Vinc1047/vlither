"""Keep food and minimap shaders in sync with their runtime uniforms."""
from pathlib import Path
import os
import hashlib
import shutil
import subprocess

repo = Path(__file__).resolve().parent.parent
sources = sorted((repo / "app/res/shaders/src").glob("fd*.slang")) + [repo / "app/res/shaders/src/mm.slang", repo / "app/res/shaders/src/bg.slang"]
common = sources[0].parent / "modules/common.slang"
outputs = [(source, stage, entry, repo / "app/res/shaders/bin" / (source.stem + suffix + ".spv"))
           for source in sources for stage, entry, suffix in (("vertex", "vs_main", "v"), ("fragment", "fs_main", "f"))]
stamp = outputs[0][3].parent / "food.buildhash"
digest = hashlib.sha256(b"rotation-minimap-v2-spirv_1_0-GLSL_330" + common.read_bytes() + b"".join(source.read_bytes() for source in sources)).hexdigest()
def fingerprint():
    return digest + "\n" + "\n".join(hashlib.sha256(path.read_bytes()).hexdigest() for _, _, _, path in outputs)
if all(path.exists() for _, _, _, path in outputs) and stamp.exists() and stamp.read_text() == fingerprint():
    raise SystemExit(0)
compiler = shutil.which("slangc") or shutil.which("slangc.exe")
if not compiler:
    sdk = Path(os.environ.get("VULKAN_SDK", "/mnt/c/VulkanSDK/1.4.357.0"))
    compiler = next((str(sdk / folder / name) for folder in ("bin", "Bin") for name in ("slangc", "slangc.exe") if (sdk / folder / name).is_file()), None)
if not compiler:
    raise SystemExit("Slang compiler not found: set VULKAN_SDK to compile food shaders.")
staged = []
try:
    for source, stage, entry, output in outputs:
        output.parent.mkdir(parents=True, exist_ok=True)
        temporary = output.with_suffix(".spv.tmp")
        staged.append((temporary, output))
        subprocess.run([compiler, str(source.relative_to(repo)), "-profile", "spirv_1_0", "-target", "spirv", "-capability", "GLSL_330", "-o", str(temporary.relative_to(repo)), "-stage", stage, "-entry", entry, "-emit-spirv-via-glsl"], cwd=repo, check=True)
    for temporary, output in staged:
        temporary.replace(output)
    stamp.write_text(fingerprint())
finally:
    for temporary, _ in staged:
        temporary.unlink(missing_ok=True)
