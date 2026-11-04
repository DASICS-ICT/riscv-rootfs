#!/usr/bin/env python3
"""Export or unpack the legacy dependencies; Nginx itself is a Git submodule."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tarfile


def inventory(root):
    return {str(p.relative_to(root)): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in sorted(root.rglob('*')) if p.is_file() and p.name != 'materials.json'}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest='action', required=True)
    export = sub.add_parser('export')
    export.add_argument('--inputs', type=Path, required=True)
    export.add_argument('--legacy-openssl', type=Path, required=True)
    export.add_argument('--output', type=Path, required=True)
    unpack = sub.add_parser('unpack')
    unpack.add_argument('--archive', type=Path, required=True)
    unpack.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=False)
    if a.action == 'export':
        paths = ['apps/ab', 'apps/haveged/repo',
                 *['libs/' + n + '/repo' for n in ('pcre', 'zlib', 'apr', 'apr-util', 'libexpat')]]
        for name in paths:
            shutil.copytree(a.inputs / name, a.output / name, symlinks=False,
                            ignore=shutil.ignore_patterns('.git', '__pycache__'))
        shutil.copytree(a.legacy_openssl, a.output / 'openssl', symlinks=False)
        record = dict(format=1, origin='Independent NGINX-playground snapshot; legacy OpenSSL install',
                      nginx='Separate apps/nginx submodule', files=inventory(a.output))
        (a.output / 'materials.json').write_text(json.dumps(record, indent=2) + '\n')
        archive = a.output.with_suffix('.tar.gz')
        with tarfile.open(archive, 'w:gz') as t:
            for f in sorted(a.output.iterdir()):
                t.add(f, arcname=f.name)
        print(archive)
    else:
        # Archives contain only material files, with no external links.
        with tarfile.open(a.archive, 'r:gz') as t:
            for member in t.getmembers():
                path = Path(member.name)
                if path.is_absolute() or '..' in path.parts or not (member.isfile() or member.isdir()):
                    raise ValueError('Unsupported archive entry: ' + member.name)
            t.extractall(a.output)
        print('MATERIALS=EXTRACTED', a.output)


if __name__ == '__main__':
    main()
