#!/usr/bin/env python3
"""Ordinary qemu-user checks only: never claim FDI protection from this runner."""
import argparse
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--qemu', required=True)
parser.add_argument('--sysroot', required=True)
parser.add_argument('--tests', type=Path, required=True)
parser.add_argument('--libraries', type=Path, required=True)
parser.add_argument('--report', type=Path, required=True)
args = parser.parse_args()
tests = args.tests.resolve()
command = [args.qemu, '-L', args.sysroot, '-E',
           f'LD_LIBRARY_PATH={args.libraries.resolve()}:{tests}', str(tests / 'dasics-dynamic')]
results = []
for case in ['normal', 'callback', 'trusted-service', 'read', 'write', 'jump', 'syscall', 'fork', 'signal', 'exec']:
    result = subprocess.run(command + [case], capture_output=True, text=True, timeout=20)
    # Native exec of a RISC-V image needs host binfmt support under qemu-user.
    unavailable = case == 'exec' and 'Exec format error' in result.stderr
    passed = (result.returncode == 0 and 'MODE protected=0 ' in result.stdout and
              f'RESULT case={"normal" if case == "exec" else case} mode=ordinary status=PASS' in result.stdout)
    results.append({'case': case, 'status': 'PASS' if passed else 'UNAVAILABLE' if unavailable else 'FAIL',
                    'returncode': result.returncode, 'stdout': result.stdout, 'stderr': result.stderr})
negative = subprocess.run(command + ['normal', '--expect-dasics'], capture_output=True, text=True, timeout=20)
results.append({'case': 'protected-mode-guard', 'status': 'PASS' if negative.returncode == 2 and
                'Expected DASICS auxv' in negative.stderr else 'FAIL', 'returncode': negative.returncode,
                'stdout': negative.stdout, 'stderr': negative.stderr})
report = {'scope': 'qemu-user ordinary mode only; no CSR/FDI validation',
          'qemu': subprocess.check_output([args.qemu, '--version'], text=True).splitlines()[0],
          'command': command, 'cases': results}
args.report.write_text(json.dumps(report, indent=2) + '\n')
for result in results:
    print(result['case'], result['status'])
raise SystemExit(any(result['status'] == 'FAIL' for result in results))
