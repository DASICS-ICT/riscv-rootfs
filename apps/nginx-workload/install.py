#!/usr/bin/env python3
"""Install applications and their shared dependencies once into an image directory."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

p=argparse.ArgumentParser()
p.add_argument('--output',required=True,type=Path)
p.add_argument('--toolchain',required=True,type=Path)
p.add_argument('--root',required=True,type=Path)
p.add_argument('--dynamic-tests',type=Path)
a=p.parse_args()
out,tc,root=a.output.resolve(),a.toolchain.resolve(),a.root.resolve()
root.mkdir(parents=True,exist_ok=False)
for name in ['usr/sbin','usr/bin','lib','etc/nginx/html','var/log/nginx','var/run','tmp/nginx/client_body','tmp/nginx/proxy','tmp/nginx/fastcgi','tmp/nginx/scgi','tmp/nginx/uwsgi']:
    (root/name).mkdir(parents=True,exist_ok=True)
readelf=str(tc/'bin/riscv64-unknown-linux-gnu-readelf')
search=[out/'prefix'/n/'lib' for n in ['openssl','pcre','zlib']]+[tc/'sysroot/lib',tc/'sysroot/usr/lib',tc/'riscv64-unknown-linux-gnu/lib']
pending=[]
for name,dest in [('nginx-no-dasics','usr/sbin'),('nginx-openssl','usr/sbin'),('ab','usr/bin'),('haveged','usr/sbin')]:
    target=root/dest/name
    shutil.copy2(out/'bin'/name,target);pending.append(target)
if a.dynamic_tests:
    tests=a.dynamic_tests.resolve()
    dest=root/'dasics/dynamic'
    dest.mkdir(parents=True)
    for name in ['dasics-dynamic','libdasics-probe.so']:
        target=dest/name
        shutil.copy2(tests/name,target);pending.append(target)
    search.insert(0,dest)
loader='ld-linux-riscv64-lp64d.so.1'
shutil.copy2(tc/'sysroot/lib'/loader,root/'lib'/loader)
pending.append(root/'lib'/loader)
while pending:
    target=pending.pop()
    info=subprocess.check_output([readelf,'-hldW',str(target)],text=True)
    assert 'RISC-V' in info, target
    needed=re.findall(r'\(NEEDED\).*\[(.*?)\]',info)
    interpreter=re.findall(r'Requesting program interpreter: (.*?)\]',info)
    if interpreter and interpreter != ['/lib/'+loader]:
        raise RuntimeError('Unexpected ELF interpreter: '+str(target))
    for name in needed:
        dest=root/'lib'/name
        if dest.exists() or (a.dynamic_tests and (root/'dasics/dynamic'/name).exists()):continue
        src=next((d/name for d in search if (d/name).is_file()),None)
        if src is None:raise RuntimeError('Missing target library: '+name)
        shutil.copy2(src,dest);pending.append(dest)
    # Preserve reviewed runtime libraries byte-for-byte; do not strip them.

# Local benchmark certificate, generated independently from the handover keys.
subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','3650','-subj','/CN=localhost','-keyout',str(root/'etc/nginx/ssl.key'),'-out',str(root/'etc/nginx/ssl.pem')],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
(root/'etc/nginx/ssl.key').chmod(0o600)
for size in [0,1,4,16,32,64,128]:
    (root/f'etc/nginx/html/file_{size}k').write_bytes(b'x'*(size*1024))
(root/'etc/nginx/nginx.conf').write_text('''# Functional workload; one foreground process.
user nginx nginx;
daemon off;
master_process off;
pid /var/run/nginx.pid;
error_log /var/log/nginx/error.log info;
events { worker_connections 32; }
http {
    access_log off;
    default_type application/octet-stream;
    gzip on;
    gzip_min_length 1;
    gzip_http_version 1.0;
    gzip_types application/octet-stream;
    ssl_session_cache off;
    server {
        listen 127.0.0.1:80;
        listen 127.0.0.1:443 ssl;
        ssl_certificate /etc/nginx/ssl.pem;
        ssl_certificate_key /etc/nginx/ssl.key;
        rewrite ^/old/(.*)$ /$1 last;
        location / { root /etc/nginx/html; }
    }
}
''')
(root/'etc/passwd').write_text('root:x:0:0:root:/root:/bin/sh\nnginx:x:101:101:nginx:/etc/nginx:/bin/false\n')
(root/'etc/group').write_text('root:x:0:\nnginx:x:101:\n')
launcher=root/'usr/bin/nginx-workload'
launcher.write_text('''#!/bin/sh
set -eu
export PATH=/usr/sbin:/usr/bin:/sbin:/bin
case "${1:-help}" in
    prepare)
        mkdir -p /var/log/nginx /var/run /tmp/nginx/client_body /tmp/nginx/proxy /tmp/nginx/fastcgi /tmp/nginx/scgi /tmp/nginx/uwsgi
        ifconfig lo 127.0.0.1 up
        nginx-no-dasics -e stderr -t -c /etc/nginx/nginx.conf
        ;;
    baseline) exec nginx-no-dasics -e stderr -c /etc/nginx/nginx.conf ;;
    origin) exec nginx-openssl -e stderr -c /etc/nginx/nginx.conf ;;
    protected)
        exec nginx-openssl -e stderr -c /etc/nginx/nginx.conf -dasics
        ;;
    ab) exec ab -n "${2:-20}" -c "${3:-1}" https://127.0.0.1/old/file_1k ;;
    *) echo 'Usage: nginx-workload prepare|baseline|origin|protected|ab [requests concurrency]'; exit 2 ;;
esac
''')
launcher.chmod(0o755)
test = root/'usr/bin/nginx-test'
shutil.copyfile(Path(__file__).with_name('test.sh'), test)
test.chmod(0o755)
print('INSTALLED',root)
