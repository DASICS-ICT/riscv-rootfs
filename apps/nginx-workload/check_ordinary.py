#!/usr/bin/env python3
"""Exercise rebuilt RISC-V binaries under user emulation, without DASICS."""
import argparse
import gzip
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import ssl
import subprocess
import time
import urllib.request

p = argparse.ArgumentParser()
p.add_argument('--output', required=True, type=Path)
p.add_argument('--toolchain', required=True, type=Path)
a = p.parse_args()
out, tc = a.output.resolve(), a.toolchain.resolve()
test = out/'userspace-check'
test.mkdir(exist_ok=True)
libpath = ':'.join(str(out/'prefix'/n/'lib') for n in ['openssl','pcre','zlib'])
runner = [shutil.which('qemu-riscv64'), '-L', str(tc/'sysroot'), '-E', 'LD_LIBRARY_PATH='+libpath]
context = ssl._create_unverified_context()
results = {'scope':'RISC-V user emulation; no DASICS activation or board testing', 'cases':[]}
subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','2','-subj','/CN=localhost','-keyout',str(test/'ssl.key'),'-out',str(test/'ssl.pem')], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
os.chmod(test/'ssl.key',0o600)
html = test/'html'; html.mkdir(exist_ok=True)
for size in [0,1,4,16,32,64,128]:
    (html/f'file_{size}k').write_bytes(b'x' * (size*1024))

def port():
    with socket.socket() as s:
        s.bind(('127.0.0.1',0))
        return s.getsockname()[1]

for binary in ['nginx-no-dasics','nginx-openssl']:
    http, https = port(), port()
    conf = test/(binary+'.conf')
    conf.write_text(f'''daemon off;
master_process off;
pid {test}/{binary}.pid;
error_log {test}/{binary}-error.log info;
events {{ worker_connections 32; }}
http {{
    access_log off;
    client_body_temp_path {test}/client_body;
    proxy_temp_path {test}/proxy;
    fastcgi_temp_path {test}/fastcgi;
    scgi_temp_path {test}/scgi;
    uwsgi_temp_path {test}/uwsgi;
    default_type application/octet-stream;
    gzip on; gzip_min_length 1; gzip_types application/octet-stream;
    server {{
        listen 127.0.0.1:{http};
        listen 127.0.0.1:{https} ssl;
        ssl_certificate {test}/ssl.pem;
        ssl_certificate_key {test}/ssl.key;
        ssl_session_cache off;
        location / {{ root {html}; }}
        rewrite ^/old/(.*)$ /$1 last;
    }}
}}
''')
    cmd = runner+[str(out/'bin'/binary),'-e',str(test/(binary+'-early-error.log')), '-p',str(test)+'/', '-c',str(conf)]
    check = subprocess.run(cmd+['-t'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
    (test/(binary+'-config.log')).write_text(check.stdout)
    if check.returncode: raise RuntimeError(check.stdout)
    with (test/(binary+'-run.log')).open('w') as log:
        proc = subprocess.Popen(cmd,stdout=log,stderr=log,start_new_session=True)
        try:
            deadline=time.monotonic()+15
            while True:
                if proc.poll() is not None: raise RuntimeError(binary+' exited at startup')
                try:
                    with socket.create_connection(('127.0.0.1',http),timeout=.3): break
                except OSError:
                    if time.monotonic()>deadline: raise
                    time.sleep(.1)
            for protocol, number in [('http',http),('https',https)]:
                for size in [0,1,4,16,32,64,128]:
                    req=urllib.request.Request(f'{protocol}://127.0.0.1:{number}/old/file_{size}k',headers={'Accept-Encoding':'gzip'})
                    with urllib.request.urlopen(req,context=context,timeout=10) as response:
                        body=response.read()
                        encoding=response.headers.get('Content-Encoding')
                        if encoding=='gzip': body=gzip.decompress(body)
                        assert response.status==200 and body==b'x'*(size*1024)
                        if size: assert encoding=='gzip'
                    results['cases'].append({'binary':binary,'protocol':protocol,'size_kib':size,'rewrite':True,'gzip':bool(size),'status':'PASS'})
            bench=subprocess.run(runner+[str(out/'bin/ab'),'-n','20','-c','2',f'https://127.0.0.1:{https}/old/file_1k'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=60)
            (test/(binary+'-ab.log')).write_text(bench.stdout)
            import re
            assert bench.returncode==0 and re.search(r'Complete requests:\s+20',bench.stdout) and re.search(r'Failed requests:\s+0',bench.stdout),bench.stdout
            results['cases'].append({'binary':binary,'client':'RISC-V ab','requests':20,'concurrency':2,'protocol':'https','status':'PASS'})
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid,signal.SIGTERM)
                try:proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid,signal.SIGKILL);proc.wait()
results['status']='PASS'
(out/'userspace-check.json').write_text(json.dumps(results,indent=2)+'\n')
print('PASS:',len(results['cases']),'checks; DASICS protection remains untested.')
