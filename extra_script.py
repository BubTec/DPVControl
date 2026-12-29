Import("env")
import os
import subprocess
import sys


def embed_webfiles():
    """Embed web files from upload/ into src/generated/ before any source is compiled."""
    project_dir = env.get("PROJECT_DIR")
    embed_script = os.path.join(project_dir, "embed_webfiles.py")
    if not os.path.exists(embed_script):
        print(f"ERROR: Embed script not found: {embed_script}")
        env.Exit(1)

    embed_env = os.environ.copy()
    embed_env["PYTHONIOENCODING"] = "utf-8:replace"
    embed_env["PYTHONUNBUFFERED"] = "1"
    result = subprocess.run(
        [sys.executable, "-u", embed_script],
        capture_output=True,
        text=True,
        cwd=project_dir,
        encoding="utf-8",
        errors="replace",
        env=embed_env,
    )
    if result.stdout:
        print(result.stdout)
    if result.stderr:
        print(result.stderr)
    if result.returncode != 0:
        print(f"ERROR: Embedding web files failed (exit code: {result.returncode})")
        env.Exit(1)


# Runs when PlatformIO loads the script, i.e. before the build graph is executed.
# embed_webfiles.py only rewrites changed files, so unchanged web files cause no recompile.
if env["PIOENV"] in ("esp32dev", "wokwi", "qemu", "qemu-stress"):
    embed_webfiles()
