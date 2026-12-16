#!/usr/bin/env python3
"""Build OpenOSC for the XE-702S: one .ZTK update file. The factory bootloader installs part 1 from it, the loader in
part 1 the two other parts from its tail (link.ld, src/loader.c).

Usage: python boards/zt702s/build.py [--all] [-v], with Python 3.9 or newer and arm-none-eabi-gcc 15: on the PATH, or its
bin folder in the variable ARM_GCC_BIN. pio run -e zt702s_firmware runs it with PlatformIO's GCC 12, whose part 1 overflows.
Output in build/zt702s/: 702S-OPENOSC.ZTK to install, osc.elf, osc.map, osc.sym.
A dev build sets OPENOSC_DEV (dev.<YYYYMMDD>.<n>): its version, in About and *IDN?, is <VERSION>-702s-dev.<YYYYMMDD>.<n>.
"""
import concurrent.futures, hashlib, json, os, pathlib, re, shutil, struct, subprocess, sys, zlib

HERE = pathlib.Path(__file__).resolve().parent
OSC = HERE.parent.parent
DRV, START = HERE / 'drivers', HERE / 'startup'
sys.path[:0] = [str(OSC / 'scripts'), str(HERE)]
import bin_to_ztk as ztk, cmsis_dsp, i18n, pack_fonts

ARM_GCC_BIN = os.environ.get('ARM_GCC_BIN') or None
GCC, GXX, OBJCOPY, SIZE, NM = (shutil.which(f'arm-none-eabi-{t}', path=ARM_GCC_BIN) for t in ('gcc', 'g++', 'objcopy', 'size', 'nm'))
BUILD = OSC / 'build' / 'zt702s'
OBJ = BUILD / 'obj'
GEN = BUILD / 'i18n'
VERSION = (OSC / 'VERSION').read_text().strip()
DEV = os.environ.get('OPENOSC_DEV', '').strip()
if DEV and not re.fullmatch(r'dev\.\d{8}\.\d+', DEV): sys.exit(f'OPENOSC_DEV={DEV!r}: expected dev.<YYYYMMDD>.<n>')
PORT_VERSION = VERSION + '-702s' + (f'-{DEV}' if DEV else '')
FREE_WARN = 4096                # bytes left in a flash part below which a build warns: a newer OpenOSC may not fit
KEY = b'ZX79AEDK'               # from the header of the stock 702S-FW-V58.ZTK
BASE1, MAX1 = 0x08001000, 256 * 2048
# Part 1 goes into the update file in whole 4 KiB, as every image up to 0.23.19 happened to. A start failure first put
# down to the 2 KiB images (GitHub #6) was a copy cut short; both kinds start on stock 1.03.51 and 1.03.58.
PAGES1 = 4096
BASE2, END2 = 0x08081000, 0x080C0000
BASE3, END3 = 0x080D2000, 0x080FF000
BLOCK_MAGIC, BLOCK_DATA = 0x3142374F, 500
P1_MAGIC = 0x3150534F            # "OSP1": the block with part 1's CRC (include/openosc/platform/self_install.hpp)
# Faces this device leaves out for flash room, each linked to the next smaller one: the 80 and 72 px reading digits (only
# the multimeter's reading without statistics and bar graph takes them) are drawn at 64 px.
DROPPED_FACES = {f'{s}_{px}': f'{s}_64' for s in ('ibm', 'mono', 'segment') for px in (80, 72)}
P2_MAGIC = 0x3350374F

OPT = '-Oz'
ARCH = ['-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard']
INC = [f'-I{p}' for p in (HERE / 'include', START, GEN / 'include', OSC / 'vendor/lvgl', OSC / 'include', OSC / 'vendor/arduinojson/src',
       cmsis_dsp.INCLUDE, OSC / 'vendor/cmsis', OSC / 'vendor/fatfs', OSC / 'vendor/fatfs/source', OSC / 'vendor/zlib/src', DRV)]
FLAGS = ARCH + [OPT, '-g', '-ffunction-sections', '-fdata-sections', '-DLV_CONF_INCLUDE_SIMPLE=1', '-DOPENOSC_BOARD=702', '-DOPENOSC_APPLICATION=1',
                f'-DOPENOSC_VERSION="{PORT_VERSION}"', '-DSCOPE_BUF=4', '-DCDC_TX_SIZE=1024u', '-DRING=512', '-DMON_NAME="openosc702 0.27"', '-DZ_SOLO', '-DNO_GZIP'] + (['-DOPENOSC_FAKE_MODULE'] if '--fake-module' in sys.argv else []) + INC + [f'-D{d}' for d in cmsis_dsp.DEFINES]
CXX = ['-std=gnu++17', '-fno-use-cxa-atexit', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics']
LTO = ['-flto']
# The C drivers and the start-up code: part 1, no LTO, warnings on.
# OpenOSC's application without the files boards/zt702s/src replaces and the parts this device has no hardware for.
DIRS = ['application', 'platform', 'storage', 'input', 'ui', 'i18n', 'screenshot', 'settings', 'calibration', 'acquisition', 'dsp',
        'measurement', 'generator', 'data', 'instrument', 'decode', 'scpi']
EXCLUDE = set((HERE / 'exclude.txt').read_text().split())


def upstream():
    out = []
    for d in DIRS:
        for p in sorted((OSC / 'src' / d).rglob('*.cpp')):
            r = p.relative_to(OSC / 'src').as_posix()
            if r in EXCLUDE or r.startswith(('storage/fat/', 'ui/fonts')) or r == 'i18n/catalog.cpp': continue
            out.append(p)
    return out + [OSC / 'src/update/crc32.cpp']


# Texts of what this hardware lacks (interleave, X-Y, swapped inputs, Bode): the code that shows them is not
# reachable here, but names them, so they would stay. Kept: names of files and of other uses.
HIDDEN = re.compile(r'interleav|^(msg_|plot_)?xy_|^channel_swapped_|^analyze_bode$')
HIDDEN_KEEP = {'archived_interleave'}
# The texts that speak of two channels, for the one this device has.
ONE_CHANNEL = {
    'header_performance': 'Record memory: total points',
    'msg_ground_both_scope_inputs': 'GROUND THE SCOPE INPUT?',
    'msg_stop_gen_set_offset_pwm': 'Stop measuring / set offset PWM',
    'msg_stop_gen_measure': 'Stop / measure',
    'msg_stop_gen_calibrate': 'Stop / calibrate',
    'msg_checks_ch1_ch2_across_all_ranges': 'Checks CH1 across all ranges',
    'software_zero_requirement': 'Keep the Scope input disconnected',
    'hardware_zero_requirement': 'Keep the Scope input grounded',
    'analyze_center_channels': 'Center channel',
    'decode_coupling': 'Source AC coupled: set DC on CH1',
    'level_module_nominal': 'Logic level, about {volts} V',
    'decoder_notice_rs485': 'Receiver RO on CH1',
}


ADDED = {                  # texts OpenOSC does not have
    'settings_battery_run_time': 'Full battery lasts',
    'settings_battery_forget': 'Relearn battery',
    'msg_battery_forget': 'RELEARN BATTERY?',
    'msg_battery_forget_action': 'Forget the learned run time',
    'settings_battery_log': 'Battery log',
    'msg_battery_log_on': 'Battery log on until restart: LOGS/BATTERY.CSV',
}


def english_catalog(used=None):
    """OpenOSC's own generator on a locale folder that lists English alone. With used, a text no source of this
    build names is left out with its identifier, the flash keeps only what the 702 can show."""
    (GEN / 'locales').mkdir(parents=True, exist_ok=True)
    (GEN / 'include/openosc/i18n').mkdir(parents=True, exist_ok=True)
    en = json.loads((OSC / 'locales/en.json').read_text(encoding='utf8'))
    own = json.loads((HERE / 'locales/en.json').read_text(encoding='utf8'))['strings']   # i18n_overlay.py: the port's own
    en['strings'].update({key: text for key, text in own.items() if key not in en['strings']})
    for key, text in ONE_CHANNEL.items():
        if key not in en['strings']: sys.exit(f'no text {key}')
        en['strings'][key] = text
    if ADDED.keys() & en['strings'].keys(): sys.exit('a text of ADDED exists already')
    en['strings'].update(ADDED)
    for key in [k for k in en['strings'] if HIDDEN.search(k) and k not in HIDDEN_KEEP and '{' not in str(en['strings'][k])]:  # named by code this board never runs
        en['strings'][key] = '-'     # i18n.py refuses an empty text
    if used is not None:   # a name the scan missed fails to compile instead of showing nothing
        en['strings'] = {key: text for key, text in en['strings'].items() if i18n.camel(key) in used}
    (GEN / 'locales/en.json').write_text(json.dumps(en, ensure_ascii=False), encoding='utf8')
    (GEN / 'locales/languages.json').write_text(json.dumps({'schema': 1, 'languages': [{'code': 'en', 'complete': True}]}))
    i18n.LOCALES, i18n.HEADER, i18n.CATALOG, i18n.ROOT = GEN / 'locales', GEN / 'include/openosc/i18n/text_id.hpp', GEN / 'catalog.cpp', GEN
    old = {p: (p.read_bytes(), p.stat()) for p in (i18n.HEADER, i18n.CATALOG) if p.exists()}
    argv, sys.argv = sys.argv, ['i18n.py', 'generate']
    rc = i18n.main()
    sys.argv = argv
    if rc: sys.exit('i18n catalog generation failed')
    for p, (data, st) in old.items():           # unchanged output keeps its time: no rebuild
        if p.read_bytes() == data: os.utime(p, ns=(st.st_atime_ns, st.st_mtime_ns))


def used_texts():
    """The TextIds the sources of this build name, after the preprocessor: code for other boards does not count."""
    cache, srcs = BUILD / 'texts_used.json', upstream() + sorted((HERE / 'src').glob('*.cpp'))
    if cache.exists() and cache.stat().st_mtime > max([p.stat().st_mtime for p in srcs + [pathlib.Path(__file__)]] + [newest_header()]):
        return set(json.loads(cache.read_text()))
    cmd = [str(GXX)] + FLAGS + CXX + ['-E', '-P', '-w']
    def scan(src):
        r = subprocess.run(cmd + [str(src)], capture_output=True, text=True, errors='replace')
        if r.returncode: sys.exit(f'{src.name} does not preprocess')
        return set(re.findall(r'::(\w+)', r.stdout))  # any qualified name: aliases (using T = TextId) count too
    with concurrent.futures.ThreadPoolExecutor(12) as pool:
        used = set().union(*pool.map(scan, srcs))
    assert 'MeasureFrequency' in used, 'the text scan missed a name used through an alias'
    cache.write_text(json.dumps(sorted(used)))
    return used


def newest_header():
    # The version a build was made with: a new one (a dev build or none) rebuilds what prints it.
    stamp = BUILD / 'version.txt'
    if not stamp.exists() or stamp.read_text() != PORT_VERSION:
        stamp.parent.mkdir(parents=True, exist_ok=True)
        stamp.write_text(PORT_VERSION)
    return max(p.stat().st_mtime for p in [OSC / 'VERSION', stamp] + [p for d in (OSC / 'include', HERE, GEN / 'include') for p in d.rglob('*.h*')])


ZERO_WAIT_END = 0x08020000  # with 224 KiB of RAM set, the flash above it has wait states
HOT_BYTES = 92 << 10       # of the 128 KB without wait states; libgcc, the tables and what link.ld names get the rest


def hot_code():
    """hot.ld: the functions used most for their size, from hot_code.txt (share of the run time, size, two columns unused here, name)."""
    rows = []
    for l in (HERE / 'hot_code.txt').read_text().splitlines():
        share, size, _, _, name = l.split(None, 4)
        if size != '0': rows.append((float(share) / int(size), int(size), re.sub(r'\.(constprop|isra|lto_priv|part|cold).*', '', name)))
    used, seen, out = 0, set(), ['*(.text.memset .text.memcpy)']
    for _, size, name in sorted(rows, reverse=True):
        if name in seen or used + size > HOT_BYTES: continue
        seen.add(name); used += size
        out.append(f'*(.text.{name} .text.{name}.*)')
    new = chr(10).join(out) + chr(10)
    f = BUILD / 'hot.ld'
    if not f.exists() or f.read_text() != new: f.write_text(new)


def circle_masks():
    """LVGL's circle masks with half the memory: 16 bit points, and never the old and the new table at once. vendor/ stays as it is."""
    s = (OSC / 'vendor/lvgl/src/draw/sw/lv_draw_sw_mask.c').read_text(encoding='utf8')
    for old, new in (('uint8_t * new_buf = lv_realloc(c->buf, radius * 6 + 6);',
                      'lv_free(c->buf); c->buf = NULL; uint8_t * new_buf = lv_malloc(radius * 6 + 6);'),
                     ('(radius + 1) * 2 * 2 * sizeof(int32_t)', '(radius + 1) * 2 * 2 * sizeof(int16_t)'),
                     ('int32_t * cir_x = lv_malloc_zeroed(', 'int16_t * cir_x = lv_malloc_zeroed('),
                     ('int32_t * cir_y = &cir_x[', 'int16_t * cir_y = &cir_x[')):
        if s.count(old) != 1: sys.exit('lv_draw_sw_mask.c is another version: look at circle_masks() in build.py')
        s = s.replace(old, new)
    f = BUILD / 'lv_draw_sw_mask.c'
    if not f.exists() or f.read_text(encoding='utf8') != s: f.write_text(s, encoding='utf8')
    return f


def compile_one(job):
    src, obj, cmd = job
    obj.parent.mkdir(parents=True, exist_ok=True)
    r = subprocess.run(cmd + ['-c', str(src), '-o', str(obj)], capture_output=True, text=True)
    return src, r.returncode, r.stderr


def main():
    if not all((GCC, GXX, OBJCOPY, SIZE, NM)): sys.exit('arm-none-eabi toolchain is neither on the PATH nor in ARM_GCC_BIN')
    BUILD.mkdir(parents=True, exist_ok=True)
    english_catalog()               # every text first: the header the sources are scanned with
    english_catalog(used_texts())
    hot_code()
    faces = {p.name: p for d in (OSC / 'src/ui/fonts', HERE / 'fonts') for p in sorted(d.glob('*.c'))
             if not p.name.startswith('cjk_') and p.stem not in DROPPED_FACES}
    pack_fonts.run(faces.values(), BUILD / 'fonts')
    headers = newest_header()
    conf = (START / 'lv_conf.h').stat().st_mtime
    jobs, objs = [], []

    def add(src, obj, cmd, stamp):
        objs.append(obj)
        if '--all' in sys.argv or not obj.exists() or obj.stat().st_mtime < max(stamp, pathlib.Path(src).stat().st_mtime):
            jobs.append((src, obj, cmd))

    cc = [str(GCC)] + FLAGS + ['-std=gnu99']
    cxx = [str(GXX)] + FLAGS + CXX
    for src in sorted((OSC / 'vendor/lvgl/src').rglob('*.c')):
        own = src.name == 'lv_draw_sw_mask.c'
        add(circle_masks() if own else src, OBJ / 'lvgl' / src.relative_to(OSC / 'vendor/lvgl/src').with_suffix('.o'),
            cc + LTO + ['-w'] + (['-I', str(src.parent)] if own else []), conf)
    for src in faces.values():                                      # part 2 by their path (link.ld): no LTO
        packed = BUILD / 'fonts' / src.name                         # pack_fonts.py: run-length coded
        add(packed if packed.exists() else src, OBJ / 'fonts' / (src.stem + '.o'), cc + ['-w'],
            max(conf, pathlib.Path(pack_fonts.__file__).stat().st_mtime))  # packed or not: a new pack_fonts.py decides again
    for src in [p for p in cmsis_dsp.SOURCES if p.name == 'arm_cmplx_mag_f32.c']:   # the real FFT is src/rfft.cpp: no tables
        add(src, OBJ / 'cmsis_dsp' / (src.stem + '.o'), cc + LTO + ['-w'], conf)
    for src in upstream():
        add(src, OBJ / 'openosc' / src.relative_to(OSC).with_suffix('.o'), cxx + LTO + ['-w'], headers)
    add(GEN / 'catalog.cpp', OBJ / 'openosc/i18n/catalog.o', cxx + LTO + ['-w'], headers)
    for src in sorted((HERE / 'src').glob('*.cpp')) + ([HERE / 'tests/wire_test.cpp'] if '--wire-test' in sys.argv else []):
        add(src, OBJ / 'zt702s' / (src.stem + '.o'), cxx + LTO + ['-Wall', '-Wextra'], headers)
    for src in sorted((OSC / 'vendor/zlib/src').glob('*.c')) + [OSC / 'vendor/fatfs/ff.c', OSC / 'vendor/fatfs/ffunicode.c']:
        add(src, OBJ / 'vendor' / (src.stem + '.o'), cc + LTO + ['-w'] + (['-DFASTEST'] if src.parent.name == 'src' else []), conf)  # zlib: level 1 only, no lazy matcher
    own = ['-Wall', '-Wextra', '-fno-builtin-printf']
    for src in sorted(DRV.glob('*.[cS]')):
        add(src, OBJ / 'drivers' / (src.name + '.o'), cc + own, headers)
    for src in sorted(START.glob('*.c')):
        add(src, OBJ / 'startup' / (src.name + '.o'), cc + own, headers)

    failed, seen = False, set()
    with concurrent.futures.ThreadPoolExecutor(12) as pool:
        for src, code, err in pool.map(compile_one, jobs):
            if code:
                failed = True
                for l in [l for l in err.splitlines() if 'error' in l][:4] if '-v' not in sys.argv else [err[:3000]]:
                    if l not in seen: print(l.replace(str(OSC), ''), file=sys.stderr)
                    seen.add(l)
            elif err.strip(): print(err[:4000], file=sys.stderr)
    if failed: sys.exit('compile failed')

    elf = BUILD / 'osc.elf'
    rsp = BUILD / 'objects.rsp'
    rsp.write_text('\n'.join('"%s"' % o.as_posix() for o in objs))
    script, ram = HERE / 'link.ld', 0x20037F00
    if '--bigram' in sys.argv:                  # for the emulator alone: to measure what the heaps and the stack really take
        script, ram = BUILD / 'bigram.ld', 0x20080000
        script.write_text((HERE / 'link.ld').read_text().replace('LENGTH = 0x37F00', 'LENGTH = 0x80000'))
    r = subprocess.run([str(GXX)] + ARCH + [OPT, '-ffunction-sections', '-fdata-sections', '-flto=12', '-flto-partition=one', '-nostartfiles', '--specs=nano.specs', '--specs=nosys.specs',
                        '-L', str(BUILD), '-T', str(script), '-Wl,--gc-sections'] + [f'-Wl,--defsym=openosc_{a}=openosc_{b}' for a, b in DROPPED_FACES.items()] + (['-Wl,-u,wire_test'] if '--wire-test' in sys.argv else []) + [f'-Wl,-Map={BUILD / "osc.map"}', f'@{rsp}', '-lm',
                        '-o', str(elf)], capture_output=True, text=True)
    err = '\n'.join(l for l in r.stderr.splitlines() if 'is not implemented and will always fail' not in l and 'in function `_' not in l
                    and 'serial compilation' not in l and "see the '-flto'" not in l)
    if err.strip(): print(err[-6000:], file=sys.stderr)
    if r.returncode: sys.exit('link failed')
    subprocess.run([str(SIZE), str(elf)], check=True)
    syms = subprocess.run([str(NM), str(elf)], check=True, capture_output=True, text=True).stdout
    (BUILD / 'osc.sym').write_text(syms)
    sym = {p[2]: int(p[0], 16) for p in (l.split() for l in syms.splitlines()) if len(p) == 3}

    p1, p2, p3 = (BUILD / f'part{n}.bin' for n in (1, 2, 3))
    subprocess.run([str(OBJCOPY), '-O', 'binary', '-R', '.part2', '-R', '.part3', str(elf), str(p1)], check=True)
    subprocess.run([str(OBJCOPY), '-O', 'binary', '-j', '.part2', str(elf), str(p2)], check=True)
    subprocess.run([str(OBJCOPY), '-O', 'binary', '-j', '.part3', str(elf), str(p3)], check=True)
    image, part2, part3 = bytearray(p1.read_bytes()), p2.read_bytes(), p3.read_bytes()
    start2, end2, start3, end3 = (sym[n] for n in ('_part2_start', '_part2_end', '_part3_start', '_part3_end'))
    if start3 != BASE3 or end3 > END3 or len(part3) != end3 - start3: sys.exit(f'part 3 at {start3:#x}..{end3:#x}, {len(part3)} bytes')
    if start2 != BASE2 or end2 > END2 or len(part2) != end2 - start2: sys.exit(f'part 2 at {start2:#x}..{end2:#x}, {len(part2)} bytes')
    crc = zlib.crc32(part2 + part3)
    info = sym['part2_info'] - BASE1
    if struct.unpack_from('<IIIII', image, info) != (P2_MAGIC, start2, end2, start3, end3): sys.exit('part2_info not where the symbol says')
    struct.pack_into('<I', image, info + 20, crc)
    p1.write_bytes(image)                       # as installed: with the CRC

    sp, reset = struct.unpack_from('<II', image)
    if not 0x20000000 < sp <= ram: sys.exit(f'stack pointer {sp:#x} outside the RAM')
    if not (BASE1 < reset < BASE1 + len(image) and reset & 1): sys.exit(f'reset vector {reset:#x} outside the image')
    if image[5] != 0x11: sys.exit(f'reset vector {reset:#x}: second byte must be 0x11 for the ZTK checksum table')
    used = len(image)
    if used > MAX1: sys.exit(f'part 1 is {used} bytes: the bootloader installs at most {MAX1}; move objects to .part2 in link.ld')
    image = bytes(image) + bytes([0xFF]) * (-used % PAGES1)
    model = ztk.ModelProfile('702S', KEY)
    while True:
        packed = ztk.ZtkContainer.pack(image, model)
        size, checksum, key = struct.unpack_from('<II8s', packed)
        if checksum & 0xFFFF: break
        if len(image) + PAGES1 > MAX1: sys.exit('checksum 0 and no room for one more page')
        image += bytes([0xFF]) * PAGES1         # a checksum of 0 is avoided: one more page moves it
    plain = ztk.ZtkCipher(key).decrypt_ecb(packed[16:])
    if key != KEY or size != len(packed) - 16 or plain[:len(image)] != image or ztk.ZtkChecksum.compute(plain) != checksum:
        sys.exit('packed file does not unpack to the image')
    out = BUILD / '702S-OPENOSC.ZTK'
    # Parts 2 and 3 behind it, as blocks on 512-byte borders (src/loader.h): the bootloader reads `size` bytes and no more.
    rest = part2 + part3
    count = -(-len(rest) // BLOCK_DATA)
    if size % PAGES1: sys.exit('the image is not whole pages: the bootloader would read into the tail')
    tail = b''.join(struct.pack('<IIHH', BLOCK_MAGIC, crc, i, count) + rest[i * BLOCK_DATA:(i + 1) * BLOCK_DATA].ljust(BLOCK_DATA, b'\xff') for i in range(count))
    # Last, part 1's own CRC (src/self_install.cpp: OpenOSC installs part 1 itself, without the bootloader's F2).
    check = struct.pack('<III', P1_MAGIC, zlib.crc32(image), len(image)).ljust(512, b'\xff')
    ztk_bytes = packed + bytes(-len(packed) % 512) + tail + check
    out.write_bytes(ztk_bytes)
    print(f'part 1: {used} of {MAX1} bytes, reset {reset:#010x}, stack {sp:#010x}')
    print(f'part 2: {len(part2)} of {END2 - BASE2} bytes')
    if sym['_trigger_end'] > ZERO_WAIT_END: sys.exit('the trigger path lies past the zero-wait flash: its event would read the DMA cursor late')
    over = sym['_hot_end'] - ZERO_WAIT_END
    print(f'part 3: {len(part3)} of {END3 - BASE3} bytes, crc of both {crc:08x}; .hot ends at {sym["_hot_end"]:#x}, '
          + (f'{over} bytes past the zero-wait 128 KiB (what link.ld names last runs with wait states)' if over > 0 else 'within the zero-wait 128 KiB'))
    print(f'RAM: {sym["end"] - 0x20000000} of {0x37F00} bytes before heap and stack')
    print(f'{out}  sha256 {hashlib.sha256(ztk_bytes).hexdigest()[:16]}')
    report_free({'part 1': MAX1 - used, 'part 2': END2 - BASE2 - len(part2), 'part 3': END3 - BASE3 - len(part3)})
    report_profile(sym)


def report_profile(sym):
    """hot_code.txt was measured on one OpenOSC version (hot_code.version): newer code that is not in it gets no
    zero-wait place, and the frame rate falls back step by step. Tell when the version built is another one."""
    base = lambda n: re.sub(r'\.(constprop|isra|lto_priv|part|cold).*', '', n)
    where = {}
    for name, address in sym.items(): where.setdefault(base(name), address)
    total = fast = 0.0
    for l in (HERE / 'hot_code.txt').read_text().splitlines():
        share, _, _, _, name = l.split(None, 4)
        total += float(share)
        address = where.get(base(name))
        if address is not None and address < ZERO_WAIT_END: fast += float(share)
    measured = (HERE / 'hot_code.version').read_text().strip()
    line = f'Run-time profile of {measured}: {100 * fast / total:.0f} % of its run time lies in the zero-wait flash'
    print(line)
    if fast < 0.95 * total:  # functions upstream renamed or moved no longer get their zero-wait place
        print(f'warning: {line}, under 95 %: measure hot_code.txt again (README, "Zero-wait flash")', file=sys.stderr)
    if measured != VERSION:
        print(f'warning: hot_code.txt was measured on {measured}, this is {VERSION}: measure it again (README, "Zero-wait flash")',
              file=sys.stderr)
        if os.environ.get('GITHUB_ACTIONS'): print(f'::warning title=Run-time profile of {measured}::{line}')


def report_free(free):
    # The three parts are fixed by the stock flash layout and cannot grow: the bootloader and the calibration
    # sit between them. Tell early when an OpenOSC update is about to stop fitting (on GitHub also as a warning).
    line = 'Flash free: ' + ', '.join(f'{k} {v} bytes' for k, v in free.items())
    print(line)
    low = [k for k, v in free.items() if v < FREE_WARN]
    if low: print(f'warning: under {FREE_WARN} bytes left in {", ".join(low)}', file=sys.stderr)
    if os.environ.get('GITHUB_ACTIONS'):
        if low: print(f'::warning title=Flash nearly full::{line}')
        summary = os.environ.get('GITHUB_STEP_SUMMARY')
        if summary:
            note = f' **(under {FREE_WARN} in {", ".join(low)})**' if low else ''
            with open(summary, 'a') as f: print(line + note, file=f, end='\n\n')


if __name__ == '__main__':
    main()
