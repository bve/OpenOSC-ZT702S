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
# 32/40 px: only digits are drawn there (reading, generator value, frequency editor), like 52..64 upstream; a theme
# that puts other text at these sizes gets ui_24's glyphs. Line metrics stay the full faces'.
source, _ = build_fonts.find(m, 'numeric_56')
for face in ('numeric_32', 'numeric_40'):
    _, instance = build_fonts.find(m, face)
    build_fonts.run([*build_fonts.converter(m), '--size', instance['size'], '--bpp', str(m['converter']['bpp']), '--format', 'lvgl',
                     '--no-compress', '--no-kerning', '--lv-include', 'lvgl.h', '--font', build_fonts.instance_path(source, instance).relative_to(OSC),
                     '--symbols', build_fonts.find(m, 'numeric_56')[1]['symbols'], '--lv-font-name', f'openosc_{face}',
                     '--lv-fallback', 'openosc_ui_24', '-o', (out / f'{face}.c').relative_to(OSC)])
    build_fonts.pin(out / f'{face}.c', *build_fonts.metrics(real / f'{face}.c'))
for f in sorted(out.glob('*.c')): print(f.name, f.stat().st_size, 'was', (real / f.name).stat().st_size)
