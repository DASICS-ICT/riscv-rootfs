#!/usr/bin/env python3
"""Build Nginx application inputs alongside the current rootfs targets."""
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

parser = argparse.ArgumentParser()
parser.add_argument('--inputs', type=Path, required=True)
parser.add_argument('--nginx-source', type=Path, default=Path(__file__).resolve().parents[1] / 'nginx')
parser.add_argument('--legacy-openssl', type=Path, required=True)
parser.add_argument('--libdasics', type=Path, required=True)
parser.add_argument('--runtime-archive', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--toolchain', type=Path, required=True)
parser.add_argument('--jobs', type=int, default=16)
parser.add_argument('--component', default='all', choices=['all', 'openssl', 'pcre', 'zlib', 'apr', 'expat', 'apr-util', 'LibDASICS', 'nginx-no-dasics', 'nginx-openssl', 'ab', 'haveged'])
args = parser.parse_args()
ROOT = args.inputs.resolve()
OUT = args.output.resolve()
TC = args.toolchain.resolve()
PREFIX = OUT / 'prefix'
OUT.mkdir(parents=True, exist_ok=True)
(OUT / 'logs').mkdir(exist_ok=True)
env = os.environ.copy()
cross = str(TC / 'bin/riscv64-unknown-linux-gnu-')
env.update(PATH=str(TC / 'bin') + ':' + env['PATH'], CC=cross+'gcc', CXX=cross+'g++', AR=cross+'ar', RANLIB=cross+'ranlib', STRIP=cross+'strip', CFLAGS='-O2 -march=rv64gc -mabi=lp64d', CXXFLAGS='-O2 -march=rv64gc -mabi=lp64d')
env.pop('CONFIG_SITE', None)
current = ''

def run(cmd, cwd, extra=None):
    cmd = [str(x) for x in cmd]
    with (OUT / 'logs' / (current+'.log')).open('a') as log:
        log.write('\n$ '+shlex.join(cmd)+'\n'); log.flush()
        subprocess.run(cmd, cwd=cwd, env=env | (extra or {}), stdout=log, stderr=subprocess.STDOUT, check=True)

def prepare(name, src):
    # Always copy into the output tree; configure never runs in input sources.
    dest = OUT / 'work' / name
    shutil.copytree(src, dest, symlinks=True, dirs_exist_ok=True, ignore=shutil.ignore_patterns('.git'))
    for d, ds, fs in os.walk(dest):
        for f in fs:
            if f in ('config.status', 'config.cache', 'config.log', '.configured-prefix', 'configdata.pm'):
                (Path(d)/f).unlink()
    return dest

def autotools(name, src, options, extra=None):
    d = prepare(name, src)
    run(['sh', 'configure', '--host=riscv64-unknown-linux-gnu', '--build=x86_64-pc-linux-gnu', '--prefix='+str(PREFIX/name), *options], d, extra)
    run(['make', '-j'+str(args.jobs)], d)
    run(['make', 'install'], d)

components = ['openssl', 'pcre', 'zlib', 'apr', 'expat', 'apr-util', 'LibDASICS', 'nginx-no-dasics', 'nginx-openssl', 'ab', 'haveged'] if args.component == 'all' else [args.component]
for current in components:
    print('BUILD', current, flush=True)
    src = ROOT / 'libs' / current / 'repo'
    if current == 'openssl':
        # Preserve the actual legacy libraries used by the approved mode-1 build.
        shutil.copytree(args.legacy_openssl, PREFIX/current, symlinks=False)
    elif current == 'pcre':
        autotools(current, src, ['--disable-cpp', '--disable-jit'])
    elif current == 'zlib':
        d = prepare(current, src)
        run(['sh', 'configure', '--prefix='+str(PREFIX/current)], d, {'CHOST':'riscv64-unknown-linux-gnu'})
        run(['make', '-j'+str(args.jobs)], d)
        run(['make', 'install'], d)
    elif current == 'apr':
        autotools(current, src, ['--disable-shared'], {'ac_cv_file__dev_zero':'yes', 'ac_cv_func_setpgrp_void':'yes', 'apr_cv_tcp_nodelay_with_cork':'yes', 'apr_cv_process_shared_works':'yes', 'apr_cv_mutex_robust_shared':'yes'})
    elif current == 'expat':
        autotools(current, ROOT/'libs/libexpat/repo/expat', ['--disable-shared', '--without-xmlwf', '--without-examples', '--without-tests'])
    elif current == 'apr-util':
        autotools(current, src, ['--disable-shared', '--with-apr='+str(PREFIX/'apr'), '--with-expat='+str(PREFIX/'expat'), '--without-crypto'])
    elif current == 'haveged':
        autotools(current, ROOT/'apps/haveged/repo', ['--disable-shared'])
        (OUT/'bin').mkdir(exist_ok=True)
        shutil.copy2(PREFIX/'haveged/sbin/haveged', OUT/'bin/haveged')
    elif current == 'LibDASICS':
        d = args.libdasics.resolve()
        p = PREFIX/current; p.mkdir(parents=True, exist_ok=True)
        shutil.copy2(args.runtime_archive, p/'libDASICS.a')
        shutil.copy2(d/'ld.lds', p/'ld.lds')
        shutil.copytree(d/'include', p/'include')
    elif current.startswith('nginx-'):
        d = OUT / 'work' / current
        run([sys.executable, Path(__file__).with_name('prepare_source.py'),
             '--source', args.nginx_source.resolve(), '--output', d], OUT)
        runner = OUT/'run-riscv.sh'
        runner.write_text('#!/bin/sh\nexec '+shlex.quote(shutil.which('qemu-riscv64') or 'qemu-riscv64')+' -L '+shlex.quote(str(TC/'sysroot'))+' "$@"\n')
        runner.chmod(0o755)
        options = ['--prefix=/etc/nginx', '--builddir=build', '--with-cc='+cross+'gcc', '--with-cpp='+cross+'g++', '--with-cc-opt=-O2 -march=rv64gc -mabi=lp64d', '--with-http_ssl_module', '--with-pcre='+str(PREFIX/'pcre'), '--with-openssl='+str(PREFIX/'openssl'), '--with-zlib='+str(PREFIX/'zlib'), '--user=nginx', '--group=nginx', '--error-log-path=/var/log/nginx/error.log', '--http-log-path=/var/log/nginx/access.log', '--pid-path=/var/run/nginx.pid', '--http-client-body-temp-path=/tmp/nginx/client_body', '--http-proxy-temp-path=/tmp/nginx/proxy', '--http-fastcgi-temp-path=/tmp/nginx/fastcgi', '--http-scgi-temp-path=/tmp/nginx/scgi', '--http-uwsgi-temp-path=/tmp/nginx/uwsgi']
        if current == 'nginx-openssl':
            options = [o + ' -DDASICS_NGINX_MODE1' if o.startswith('--with-cc-opt=') else o for o in options]
            options += ['--with-libdasics='+str(PREFIX/'LibDASICS'), '--with-ld-opt=-no-pie']
        run(['sh', 'auto/configure', *options], d, {'NGX_TEST_RUNNER':str(runner)})
        run(['make', '-j'+str(args.jobs)], d)
        (OUT/'bin').mkdir(exist_ok=True)
        shutil.copy2(d/'build/nginx', OUT/'bin'/current)
    elif current == 'ab':
        d = ROOT/'apps/ab'
        (OUT/'bin').mkdir(exist_ok=True)
        run([cross+'gcc', '-O2', '-march=rv64gc', '-mabi=lp64d', '-D_REENTRANT', '-D_GNU_SOURCE', '-D_LARGEFILE64_SOURCE', '-DHAVE_OPENSSL', '-I'+str(PREFIX/'apr/include/apr-1'), '-I'+str(PREFIX/'apr-util/include/apr-1'), '-I'+str(PREFIX/'openssl/include'), 'ab.c', '-o', OUT/'bin/ab', PREFIX/'apr-util/lib/libaprutil-1.a', PREFIX/'apr/lib/libapr-1.a', PREFIX/'expat/lib/libexpat.a', '-L'+str(PREFIX/'openssl/lib'), '-lssl', '-lcrypto', '-lm', '-lpthread', '-ldl'], d)
    print('BUILT', current, flush=True)
