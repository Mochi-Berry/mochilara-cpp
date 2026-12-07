#!/usr/bin/env bash
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LANE_ROOT="/e/bcf/mochilara"
MBJS="/e/bcf/mochiberry/build/mbjs.exe"
MBJS_DELTA="/e/bcf/mochiberry/build_delta/mbjs.exe"
HOST_BIN="/tmp/laravelcpp_smoke.exe"
CONFIG="$ROOT/config/mochi.json"
BACKUP="/tmp/mochi.json.smoke.bak"

pass=0; fail=0
lane_pid=""
host_pid=""

cleanup() {
  if [ -n "$lane_pid" ]; then kill "$lane_pid" 2>/dev/null; fi
  if [ -n "$host_pid" ]; then kill "$host_pid" 2>/dev/null; fi
  if [ -f "$BACKUP" ]; then cp "$BACKUP" "$CONFIG"; fi
}
trap cleanup EXIT

cp "$CONFIG" "$BACKUP"

if ! "$MBJS" -m "$LANE_ROOT/scripts/bridge-selfcheck.js" >/dev/null 2>&1; then
  if [ -f "$MBJS_DELTA" ]; then cp "$MBJS_DELTA" "$MBJS"; fi
fi

# Apply the committed threading patch to the (gitignored) vendor tree if needed.
if [ -f "$ROOT/vendor/illuminate/server/Illuminate/Http/Server.h" ]; then
  if ! grep -q "std::thread worker" "$ROOT/vendor/illuminate/server/Illuminate/Http/Server.h"; then
    (cd "$ROOT" && patch -p1 < "$ROOT/packages/mochi/bridge/patches/server-threading.patch") >/tmp/smoke_patch.log 2>&1
    if [ $? -ne 0 ]; then echo "PATCH: FAIL"; cat /tmp/smoke_patch.log; exit 1; fi
  fi
fi
echo "PATCH: PASS"

inc="-I."
for d in "$ROOT"/vendor/*/; do for p in "$d"*/; do inc="$inc -I$p"; done; done
g++ -std=c++17 $inc -o "$HOST_BIN" \
  "$ROOT/laravelcpp.cpp" "$ROOT/public/http_cli.cpp" "$ROOT/bootstrap/app.cpp" \
  "$ROOT/bootstrap/providers.cpp" "$ROOT/bootstrap/helpers.cpp" "$ROOT/config/app.cpp" \
  "$ROOT/routes/web.cpp" "$ROOT/routes/api.cpp" -lws2_32 >/tmp/smoke_build.log 2>&1
if [ $? -ne 0 ]; then echo "BUILD: FAIL"; cat /tmp/smoke_build.log; exit 1; fi
echo "BUILD: PASS"

run_check() {
  local name="$1"; shift
  if "$@" >/tmp/smoke_step.log 2>&1; then echo "$name: PASS"; pass=$((pass+1)); else echo "$name: FAIL"; cat /tmp/smoke_step.log; fail=$((fail+1)); fi
}

# suites that do not need the bridge servers
run_check "SELF-CHECK" bash -c "cd $LANE_ROOT && $MBJS -m scripts/bridge-selfcheck.js | grep -q '0 failed'"
run_check "MOCHI-SUITE" bash -c "cd $LANE_ROOT && $MBJS -m scripts/test-framework.js | grep -q 'failed 0'"

# flip config enabled
/c/Python314/python.exe - "$CONFIG" <<'PY'
import json,sys
p=sys.argv[1]
d=json.load(open(p))
d["enabled"]=True
json.dump(d,open(p,"w"),indent=2)
f=open(p,"a"); f.write(chr(10)); f.close()
PY

# start lane
cd "$LANE_ROOT"
"$MBJS" -m scripts/bridge-lane.js >/tmp/smoke_lane.log 2>&1 &
lane_pid=$!
# start host
cd "$ROOT"
"$HOST_BIN" artisan serve --host=127.0.0.1 --port=8000 >/tmp/smoke_host.log 2>&1 &
host_pid=$!

for i in $(seq 1 40); do
  code=$(curl -s -o /dev/null -w "%{http_code}" http://127.0.0.1:18723/__mochi/health 2>/dev/null)
  [ "$code" = "200" ] && break
  sleep 0.5
done
for i in $(seq 1 40); do
  code=$(curl -s -o /dev/null -w "%{http_code}" http://127.0.0.1:8000/mochi/health 2>/dev/null)
  [ "$code" = "200" ] && break
  sleep 0.5
done

run_check "HOST->LANE" bash -c "curl -s http://127.0.0.1:8000/mochi/whoami | grep -q mochilara"
run_check "LANE->HOST" bash -c "curl -s http://127.0.0.1:18723/host-whoami | grep -q laravelcpp"
run_check "P8-FLOW" bash -c "curl -s 'http://127.0.0.1:8000/mochi/access-demo?resource=public' | grep -q host-owned"

echo ""
echo "SMOKE: $pass passed / $fail failed"
if [ $fail -eq 0 ]; then exit 0; else exit 1; fi
