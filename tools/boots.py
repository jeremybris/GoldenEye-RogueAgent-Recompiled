# Starts a level many times over for a few seconds, to catch a crash that only some starts have; keeps each crash's log and dump.
# usage: python -P tools/boots.py <level> <rounds> [--exe other\GoldenEyeRA.exe] [--seconds 7] [--copies 4] [--first 4] [--keep-cache]
# Every copy has its own folder under out\sweep (hard links to the build); only the processes started here are closed.
import os, shutil, subprocess, sys, time
from pathlib import Path
a = sys.argv[1:]
opt = lambda n, d: a[a.index(n) + 1] if n in a else d
root = Path(__file__).resolve().parent.parent
build, level, rounds = root / 'out/build/release', a[0], int(a[1])
exe, secs = Path(opt('--exe', str(build / 'GoldenEyeRA.exe'))), float(opt('--seconds', 7))
first, copies = int(opt('--first', 4)), int(opt('--copies', 4))
keep = root / 'analysis/boots'; keep.mkdir(parents=True, exist_ok=True)
dirs = [root / f'out/sweep/{first + i}' for i in range(copies)]
for d in dirs:
    (d / 'assets').mkdir(parents=True, exist_ok=True)
    for f, src in [('GoldenEyeRA.exe', exe)] + [(n, build / n) for n in ('GoldenEyeRA.dll', 'dxcompiler.dll', 'dxil.dll', 'assets/GoldenEye.iso')]:
        (d / f).unlink(missing_ok=True)
        try: os.link(src, d / f)
        except OSError: shutil.copy2(src, d / f)
    (d / 'settings.toml').write_text("display_mode = 'windowed'\nwidth = 640\nheight = 360\nrenderer = '%s'\npause_on_focus_loss = false\n" % opt('--renderer', 'd3d12'))
env = dict(os.environ, GE_LEVEL=level, GE_NO_MOVIES='1', XBE_VERBOSE='1')
bad = 0
for r in range(rounds):
    ps = []
    for d in dirs:
        for x in ('logs', 'CrashDumps'): shutil.rmtree(d / x, ignore_errors=True)
        ps.append(subprocess.Popen([str(d / 'GoldenEyeRA.exe')], cwd=d, env=env)); time.sleep(0.15)
    time.sleep(secs)
    for i, (d, p) in enumerate(zip(dirs, ps)):
        if p.poll() is None: p.kill(); p.wait(); continue
        bad += 1
        to = keep / f"{opt('--name', 'new')}-{level}-{r}-{i}"; shutil.rmtree(to, ignore_errors=True); to.mkdir()
        for x in ('logs', 'CrashDumps'):
            if (d / x).exists(): shutil.copytree(d / x, to / x)
        print(f'round {r} copy {i}: exit {p.returncode & 0xffffffff:08X}, kept in {to}')
print(f'{bad} of {rounds * copies} starts ended by themselves')
