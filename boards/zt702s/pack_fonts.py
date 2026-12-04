#!/usr/bin/env python3
"""Text faces with LVGL's run-length coded glyph bitmaps (LV_USE_FONT_COMPRESSED), from the generated uncompressed
faces: src/ui/fonts, and those with English alone in fonts/ here (fonts.py). No drawing changes: every glyph is decoded again here and compared. Small faces stay as they are (drawn often, little to win)."""
import pathlib, re, sys

SMALLEST = 5000     # bytes of bitmap


class Bits:
    def __init__(self): self.s = []
    def put(self, v, n): self.s += [v >> (n - 1 - i) & 1 for i in range(n)]
    def bytes(self):
        s = self.s + [0] * (-len(self.s) % 8)
        return bytes(int(''.join(map(str, s[i:i + 8])), 2) for i in range(0, len(s), 8)) + b'\0'     # the reader looks one byte ahead


def encode(p):
    b, i, prev = Bits(), 0, None
    while i < len(p):
        b.put(p[i], 4)
        if prev != p[i]: prev = p[i]; i += 1; continue
        i += 1                                      # the second of a run: from here one bit a repetition
        run = 0
        while i + run < len(p) and p[i + run] == prev: run += 1
        run = min(run, 73)
        for _ in range(min(run, 10)): b.put(1, 1)
        i += run
        if run > 10: b.put(1, 1); b.put(run - 10, 6)
        elif i < len(p): b.put(0, 1)
        if i < len(p): b.put(p[i], 4); prev = p[i]; i += 1
    return b.bytes()


def decode(data, count):
    """lv_font_fmt_txt.c's rle_next."""
    pos, prev, state, n, out = 0, 0, 0, 0, []
    def get(k):
        nonlocal pos
        v = int.from_bytes(data[pos >> 3:(pos >> 3) + 2].ljust(2, b'\0'), 'big') >> (16 - (pos & 7) - k) & ((1 << k) - 1)
        pos += k
        return v
    while len(out) < count:
        if state == 0:
            first = pos == 0
            v = get(4)
            if not first and v == prev: n, state = 0, 1
            prev = v
        elif state == 1:
            one = get(1); n += 1
            if one and n < 11: v = prev
            elif one:
                n = get(6)
                if n: v, state = prev, 2
                else: v = prev = get(4); state = 0
            else: v = prev = get(4); state = 0
        else:
            v = prev; n -= 1
            if n == 0: v = prev = get(4); state = 0
        out.append(v)
    return out


def filtered(p, w):
    return p[:w] + [p[i] ^ p[i - w] for i in range(w, len(p))]


def pack(src, dst):
    text = src.read_text(encoding='utf8')
    m = re.search(r'(glyph_bitmap\[\] = \{)(.*?)(\n\};)', text, re.S)
    raw = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]+)', re.sub(r'/\*.*?\*/', '', m[2], flags=re.S)))
    if len(raw) < SMALLEST or '.bpp = 4' not in text or '.bitmap_format = 0' not in text:
        if dst.exists(): dst.unlink()
        return len(raw), len(raw)
    glyph = re.compile(r'\{\.bitmap_index = (\d+)(, \.adv_w = \d+, \.box_w = )(\d+)(, \.box_h = )(\d+)')
    best = None
    for prefilter in (1, 0):
        out = bytearray()
        def one(g):
            at, w, h = int(g[1]), int(g[3]), int(g[5])
            start = len(out)
            if w * h:
                nibbles = [v for x in raw[at:at + (w * h + 1) // 2] for v in (x >> 4, x & 15)][:w * h]
                p = filtered(nibbles, w) if prefilter else nibbles
                data = encode(p)
                if decode(data, len(p)) != p: sys.exit(f'{src.name}: a glyph does not decode to itself')
                out.extend(data)
            return f'{{.bitmap_index = {start}{g[2]}{w}{g[4]}{h}'
        table = glyph.sub(one, text)
        if best is None or len(out) < len(best[0]): best = bytes(out), table, 1 if prefilter else 2
    data, table, fmt = best
    rows = ',\n'.join('    ' + ', '.join(f'0x{x:x}' for x in data[i:i + 16]) for i in range(0, len(data), 16))
    table = re.sub(r'(glyph_bitmap\[\] = \{).*?(\n\};)', lambda g: g[1] + '\n' + rows + g[2], table, count=1, flags=re.S)
    new = table.replace('.bitmap_format = 0', f'.bitmap_format = {fmt}')
    if not dst.exists() or dst.read_text(encoding='utf8') != new: dst.write_text(new, encoding='utf8')
    return len(raw), len(data)


def run(faces, out):
    out.mkdir(parents=True, exist_ok=True)
    total = [0, 0]
    for s in faces:
        dst = out / s.name
        stamp = max(s.stat().st_mtime, pathlib.Path(__file__).stat().st_mtime)
        done = out / (s.name + '.done')
        if done.exists() and done.stat().st_mtime > stamp: continue
        a, b = pack(s, dst)
        done.touch()
        total[0] += a; total[1] += b
        print(f'{s.stem}: {a} -> {b}')
    if total[0]: print(f'fonts: {total[0]} -> {total[1]}')
