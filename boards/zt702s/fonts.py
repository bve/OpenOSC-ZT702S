#!/usr/bin/env python3
"""The text faces with the characters of the languages this build carries (English), by OpenOSC's own font
generator (scripts/build_fonts.py: pinned sources, lv_font_conv through npx). The generated files go to
fonts/ here, which is committed: run this only after texts changed that need new characters.
Needs the network once (font sources, lv_font_conv) and `pip install fonttools`."""
import json, pathlib, shutil, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
OSC = HERE.parent.parent
sys.path.insert(0, str(OSC / 'scripts'))
import build_fonts, i18n

loc = OSC / 'build/zt702s/font-locales'
loc.mkdir(parents=True, exist_ok=True)
shutil.copy(OSC / 'locales/en.json', loc / 'en.json')
(loc / 'languages.json').write_text(json.dumps({'schema': 1, 'languages': [{'code': 'en', 'complete': True}]}))
i18n.LOCALES = loc
real = build_fonts.OUTPUT
out = HERE / 'fonts'
out.mkdir(exist_ok=True)
for f in real.glob('*.txt'):                   # the bytes as committed: the working tree may hold CRLF
    (out / f.name).write_bytes(subprocess.run(['git', 'show', 'HEAD:src/ui/fonts/' + f.name], cwd=OSC, check=True, capture_output=True).stdout)
build_fonts.OUTPUT = out
m = build_fonts.manifest()
build_fonts.converter = lambda m: ['npx.cmd' if sys.platform == 'win32' else 'npx', '--yes', f"{m['converter']['package']}@{m['converter']['version']}"]
plan = build_fonts.plan
# No CJK subsets (startup/no_cjk.c stands in for them) and no Cyrillic: the manifest's default symbols carry it for
# Russian units, English never shows it. The line metrics still come from the full default set.
build_fonts.plan = lambda m: ({f: [c for c in cs if not 0x400 <= c <= 0x4FF] for f, cs in plan(m)[0].items()}, {})
build_fonts.generate(m, False)
for f in sorted(out.glob('*.c')): print(f.name, f.stat().st_size, 'was', (real / f.name).stat().st_size)
