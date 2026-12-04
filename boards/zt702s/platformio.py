"""env:zt702s_firmware: runs build.py with PlatformIO's toolchain in place of PlatformIO's own build."""
import os
from pathlib import Path
import subprocess

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
if env.IsCleanTarget():
    import shutil
    shutil.rmtree(root / "build/zt702s", ignore_errors=True)
    env.Exit(0)
toolchain = Path(env.PioPlatform().get_package_dir("toolchain-gccarmnoneeabi")) / "bin"
env.Exit(subprocess.run([env.subst("$PYTHONEXE"), str(root / "boards/zt702s/build.py")],
                        env={**os.environ, "ARM_GCC_BIN": str(toolchain)}).returncode)
