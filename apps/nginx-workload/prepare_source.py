#!/usr/bin/env python3
"""Copy pinned upstream Nginx into a fresh build tree and apply the tracked patch."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def prepare(source, output):
    source, output = source.resolve(), output.resolve()
    workload = Path(__file__).resolve().parent
    lock = json.loads((workload / 'source.lock.json').read_text())
    patch = workload / lock['patch']
    digest = hashlib.sha256(patch.read_bytes()).hexdigest()
    if digest != lock['patch_sha256']:
        raise RuntimeError('Nginx patch differs from source.lock.json')
    head = subprocess.check_output(['git', '-C', source, 'rev-parse', 'HEAD'], text=True).strip()
    if head != lock['upstream_commit']:
        raise RuntimeError('Nginx submodule must be at the pinned upstream commit')
    if subprocess.check_output(['git', '-C', source, 'status', '--porcelain']):
        raise RuntimeError('Nginx submodule must be clean')
    if output == source or source in output.parents or output in source.parents:
        raise RuntimeError('Nginx build tree must be separate from its source')
    if output.exists():
        shutil.rmtree(output)
    output.mkdir(parents=True)
    # Archive only committed upstream files; no generated or ignored inputs.
    with tempfile.TemporaryFile() as archive:
        subprocess.run(['git', '-C', source, 'archive', head], stdout=archive, check=True)
        archive.seek(0)
        subprocess.run(['tar', '-xf', '-', '-C', output], stdin=archive, check=True)
    # Do not discover the enclosing rootfs/LinkNan Git worktree when applying.
    env = os.environ | {'GIT_CEILING_DIRECTORIES': str(output.parent)}
    subprocess.run(['git', 'apply', '--check', patch], cwd=output, env=env, check=True)
    subprocess.run(['git', 'apply', patch], cwd=output, env=env, check=True)



if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    prepare(a.source, a.output)
