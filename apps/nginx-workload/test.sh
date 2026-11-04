#!/bin/sh
# Invoked by the same UART case runner as the basic/kernel/AMO tests.
set -eu
export PATH=/usr/sbin:/usr/bin:/sbin:/bin
mode=${1:-}
case "$mode" in origin|protected) ;; *) exit 2 ;; esac
logs=$(mktemp -d /tmp/nginx-test.XXXXXX)
np= hp=
cleanup() {
    rc=$?
    trap - EXIT
    if [ -n "$np" ]; then kill "$np" 2>/dev/null || true; wait "$np" || true; fi
    if [ -n "$hp" ]; then kill "$hp" 2>/dev/null || true; wait "$hp" || true; fi
    if [ "$rc" -ne 0 ]; then cat "$logs/nginx.log" 2>/dev/null || true; fi
    echo "NGINX_TEST_END mode=$mode status=$rc"
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
# Do not let an existing server accidentally satisfy this test.
if netstat -lnt | grep -qE ':(80|443) '; then
    echo 'Nginx test requires idle localhost ports 80 and 443' >&2
    exit 1
fi
nginx-workload prepare
haveged -F -w 1024 >"$logs/haveged.log" 2>&1 &
hp=$!
nginx-workload "$mode" >"$logs/nginx.log" 2>&1 &
np=$!
ready=0
for i in $(seq 1 180); do
    kill -0 "$np"
    if netstat -lnt | grep -q ':443 '; then ready=1; break; fi
    sleep 1
done
test "$ready" = 1
echo "NGINX_TEST_BEGIN mode=$mode"
for size in 0 1 4 16 32 64 128; do
    wget -q -O "$logs/body" "http://127.0.0.1/old/file_${size}k"
    cmp "$logs/body" "/etc/nginx/html/file_${size}k"
done
echo 'NGINX_BODY files=7 result=PASS'
echo "NGINX_AB_BEGIN mode=$mode"
rc=0
if [ "$mode" = protected ]; then
    ab -t 60 -n 1000000 -c 4 https://127.0.0.1/old/file_1k >"$logs/ab.log" 2>&1 || rc=$?
else
    ab -n 20 -c 1 https://127.0.0.1/old/file_1k >"$logs/ab.log" 2>&1 || rc=$?
fi
cat "$logs/ab.log"
echo "NGINX_AB_END status=$rc"
test "$rc" = 0
# ab can exit zero with failed requests or HTTP error responses.
awk '
    /^Complete requests:/ { complete=$3; seen_complete++ }
    /^Failed requests:/ { failed=$3; seen_failed++ }
    /^Non-2xx responses:/ { bad=$3 }
    END { exit !(seen_complete == 1 && complete > 0 && seen_failed == 1 && failed == 0 && bad == 0) }
' "$logs/ab.log"
kill -0 "$np"
kill "$np"
wait "$np"
np=
