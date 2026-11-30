import argparse
from pathlib import Path
p=argparse.ArgumentParser(); p.add_argument('--build',required=True); a=p.parse_args()
root=Path(a.build).resolve()
if not (root/'prepared.json').is_file(): raise SystemExit('Refusing to clean an unowned build directory')
for pattern in ('*.o','*.d'):
    for f in root.glob(pattern):
        if f.name!='crt1.o' and f.is_file() and not f.is_symlink(): f.unlink()
print('Removed owned intermediate objects only; binaries and evidence retained.')
