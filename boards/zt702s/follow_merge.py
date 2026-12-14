#!/usr/bin/env python3
"""Merges an OpenOSC release into this port and settles what does not concern the ZT-702S by itself.

Usage: python boards/zt702s/follow_merge.py <tag>   (the tag fetched already; run by .github/workflows/zt702s-follow.yml)

After git merge, each conflicting file is one of:
- the generated i18n tables: made again from locales/ and the port's own texts (i18n_overlay.py), also after a clean merge;
- OpenOSC's alone for this device: a source neither the 702 firmware (build.py) nor the Wireless Module builds, a test,
  or documentation outside the port's own: OpenOSC's version is taken, and the file is named in the report;
- another Markdown file outside boards/ (a README in src/): both texts are kept (git merge-file --union);
- the port's: anything else (shared code the 702 builds, headers, scripts, the module). It stays a conflict, the
  merge is aborted and the files are named: those are merged by hand.
Prints a Markdown report; exit 0 when the merge is committed, 1 when files are left to merge by hand."""
import pathlib, subprocess, sys

HERE = pathlib.Path(__file__).resolve().parent
OSC = HERE.parents[1]
TABLES = {'include/openosc/i18n/text_id.hpp', 'src/i18n/catalog.cpp'}
sys.path.insert(0, str(HERE))
import build  # noqa: E402  (no toolchain needed for its source list)


def git(*args, check=True):
    return subprocess.run(['git', *args], cwd=OSC, check=check, capture_output=True, text=True).stdout


def upstream_wins(path, built):
    """True for a file whose OpenOSC version may simply be taken: nothing of the 702 depends on it."""
    if path.startswith(('boards/', '.github/')) or path in TABLES: return False
    if path.startswith(('test/', 'docs/')) or (path.endswith('.md') and '/' not in path): return True
    return path.startswith('src/') and path.endswith(('.cpp', '.c')) and not path.startswith(('src/esp32/', 'src/i18n/')) \
        and path not in built


def union(path):
    """Keeps both sides' lines of a conflicting text file: the merge base, ours and OpenOSC's from the index."""
    base, ours, theirs = (OSC / f'.git-union-{i}' for i in (1, 2, 3))
    for i, f in zip((1, 2, 3), (base, ours, theirs)): f.write_bytes(subprocess.run(['git', 'show', f':{i}:{path}'], cwd=OSC, capture_output=True).stdout)
    subprocess.run(['git', 'merge-file', '--union', str(ours), str(base), str(theirs)], cwd=OSC)
    (OSC / path).write_bytes(ours.read_bytes())
    for f in (base, ours, theirs): f.unlink()


def main(tag):
    built = {p.relative_to(OSC).as_posix() for p in build.upstream()}
    before = git('rev-parse', 'HEAD')
    merged = subprocess.run(['git', 'merge', '--no-edit', '-m', f'Merge OpenOSC {tag}', tag], cwd=OSC,
                            capture_output=True, text=True).returncode == 0
    conflicts = git('diff', '--name-only', '--diff-filter=U').split()
    theirs = [p for p in conflicts if upstream_wins(p, built)]
    both = [p for p in conflicts if p.endswith('.md') and not p.startswith('boards/') and p not in theirs]
    by_hand = [p for p in conflicts if p not in theirs and p not in both and p not in TABLES]
    if by_hand:
        git('merge', '--abort')
        print(f'OpenOSC {tag} does not merge by itself. Shared code of the ZT-702S conflicts, merge these by hand:')
        for p in by_hand: print(f'- `{p}`')
        if theirs: print('\nOpenOSC\'s version would have been taken for:\n' + ''.join(f'- `{p}`\n' for p in theirs))
        return 1
    for p in theirs: git('checkout', '--theirs', '--', p)
    for p in both: union(p)
    for p in [p for p in conflicts if p in TABLES]: git('checkout', '--ours', '--', p)
    if subprocess.run([sys.executable, str(HERE / 'i18n_overlay.py'), 'generate'], cwd=OSC, capture_output=True).returncode:
        git('merge', '--abort', check=False)
        print(f'The i18n tables of OpenOSC {tag} with the port\'s texts do not generate: `python boards/zt702s/i18n_overlay.py check`.')
        return 1
    git('add', '--', *TABLES, *theirs, *both)
    staged = subprocess.run(['git', 'diff', '--cached', '--quiet'], cwd=OSC).returncode != 0
    if not merged: git('commit', '-q', '--no-edit')
    elif staged and git('rev-parse', 'HEAD') != before: git('commit', '-q', '--amend', '--no-edit')  # the tables a clean merge left stale
    elif staged: git('commit', '-q', '-m', 'Generate the i18n tables')  # already merged before
    print(f'OpenOSC {tag} merged.')
    if theirs:
        print('\nNot built for the ZT-702S, OpenOSC\'s version taken:')
        for p in theirs: print(f'- `{p}`')
    if both:
        print('\nBoth texts kept, check them:')
        for p in both: print(f'- `{p}`')
    out = subprocess.run([sys.executable, str(HERE / 'i18n_overlay.py'), 'check'], cwd=OSC, capture_output=True, text=True).stdout
    notes = [l for l in out.splitlines() if 'port texts' in l or 'OpenOSC has these' in l]
    if notes: print('\nTexts:\n' + ''.join(f'- {l}\n' for l in notes))
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 2: sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
