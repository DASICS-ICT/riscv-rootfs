#!/usr/bin/env python3
"""Verify vendor identities and transform only task-owned archive copies."""
import argparse, hashlib, json, os, shutil, subprocess
from pathlib import Path

def sha(path): return hashlib.sha256(Path(path).read_bytes()).hexdigest()
def prepare(source, build, prefix):
    source, build=Path(source),Path(build)
    build.mkdir(parents=True,exist_ok=True)
    lock=json.loads((source/'dependencies.json').read_text())
    for name,digest in lock['archives'].items():
        if sha(source/'libs'/name)!=digest: raise RuntimeError('vendor identity mismatch: '+name)
    for name,digest in lock['header'].items():
        if sha(source/name)!=digest: raise RuntimeError('header identity mismatch: '+name)
    tools={name:{'path':str(Path(prefix+name).resolve()),'sha256':sha(prefix+name)} for name in ('gcc','ar','objcopy','objdump','readelf','nm')}
    support={}
    for name in ('libgcc.a','libgcc_eh.a'):
        path=Path(subprocess.check_output([prefix+'gcc','-print-file-name='+name],text=True).strip()).resolve()
        support[name]={'path':str(path),'sha256':sha(path)}
    identity={'vendor':lock,'tools':tools,'mapping':sha(source/'symbols.map'),'prepare':sha(source/'prepare.py'),
              'makefile':sha(source/'Makefile'),'support':support}
    signature=json.dumps(identity,sort_keys=True)
    stamp=build/'prepared.json'
    expected=['libc-trusted.a','u_libc.a','u_libpcre.a','crt1.o']
    if stamp.exists() and stamp.read_text()==signature+'\n' and all((build/f).exists() for f in expected): return
    shutil.copyfile(source/'libs/libc.a',build/'libc-trusted.a')
    subprocess.run([prefix+'ar','d',str(build/'libc-trusted.a'),'dasics_lib_call.o'],check=True)
    for name in ('u_libc.a','u_libpcre.a'):
        subprocess.run([prefix+'objcopy','--prefix-alloc-sections=.pcre.u',
                        '--redefine-syms='+str(source/'symbols.map'),str(source/'libs'/name),str(build/name)],check=True)
    shutil.copyfile(source/'libs/crt1.o',build/'crt1.o')
    (build/'dependencies.json').write_text(json.dumps(identity,indent=2)+'\n')
    stamp.write_text(signature+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--source',required=True); p.add_argument('--build',required=True); p.add_argument('--prefix',required=True)
    a=p.parse_args(); prepare(a.source,a.build,a.prefix)
