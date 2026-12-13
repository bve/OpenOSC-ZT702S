#!/usr/bin/env python3
"""The port's own texts (boards/zt702s/locales/<code>.json) over OpenOSC's locales/, which stay exactly as OpenOSC has
them, so that a new OpenOSC release merges without touching them.

Usage: python boards/zt702s/i18n_overlay.py generate|check
generate writes include/openosc/i18n/text_id.hpp and src/i18n/catalog.cpp from both (OpenOSC's scripts/i18n.py does the
work), check says whether they are current. A text OpenOSC has itself by now is taken from OpenOSC. A complete language
without one of the port's texts gets the English one: a language OpenOSC adds never stops a merge."""
import json, pathlib, shutil, sys

HERE = pathlib.Path(__file__).resolve().parent
OSC = HERE.parents[1]
sys.path.insert(0, str(OSC / 'scripts'))
import i18n  # noqa: E402


def read(path):
    return json.loads(path.read_text(encoding='utf8'))


def overlay(out):
    """Writes locales/ with the port's texts into out; returns the texts OpenOSC took over and those filled in English."""
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    complete = {l['code'] for l in read(OSC / 'locales/languages.json')['languages'] if l.get('complete')}
    english = read(HERE / 'locales/en.json')['strings']
    taken, filled = set(), {}
    for path in sorted((OSC / 'locales').glob('*.json')):
        data = read(path)
        if path.name != 'languages.json':
            code, own_path = path.stem, HERE / 'locales' / path.name
            own = read(own_path)['strings'] if own_path.exists() else {}
            for key in english:
                if key in data['strings']: taken.add(key)
                elif key in own: data['strings'][key] = own[key]
                elif code in complete:
                    data['strings'][key] = english[key]
                    filled.setdefault(code, []).append(key)
        (out / path.name).write_text(json.dumps(data, ensure_ascii=False, indent=4) + '\n', encoding='utf8')
    return taken, filled


def main(argv):
    if len(argv) != 1 or argv[0] not in ('generate', 'check'): sys.exit(__doc__)
    out = OSC / 'build/i18n-702/locales'
    taken, filled = overlay(out)
    if taken: print('OpenOSC has these port texts itself now (drop them from boards/zt702s/locales):', ', '.join(sorted(taken)))
    for code, keys in filled.items(): print(f'{code}: {len(keys)} port texts in English (translate them in boards/zt702s/locales/{code}.json)')
    i18n.LOCALES = out
    return i18n.main(argv)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
