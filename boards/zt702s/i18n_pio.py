"""PlatformIO pre-script before scripts/build.py: its translation check reads the port's texts too (i18n_overlay.py)."""
from pathlib import Path
import sys

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
sys.path.insert(0, str(root / "boards/zt702s"))
import i18n_overlay  # noqa: E402

out = root / "build/i18n-702/locales"
i18n_overlay.overlay(out)
i18n_overlay.i18n.LOCALES = out  # scripts/build.py imports this same module
