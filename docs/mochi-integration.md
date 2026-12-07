# MochiLara integration

LaravelCpp stays dominant. The MochiLara lane runs as a separate process on
`127.0.0.1` and is reached through the `bridge-v1` envelope (see
`mochi_modules/bridge/contract/bridge-v1.json` in the Mochi repo).

## Enable

Edit `config/mochi.json`:

```json
{ "enabled": true, "host": "127.0.0.1", "port": 18723, "prefix": "/mochi" }
```

Start the lane first:

```powershell
cd E:\bcf\mochilara
mbjs.exe -m scripts/bridge-lane.js
```

Then `laravelcpp http GET /mochi/health`.

## License

LaravelCpp is GPL-3.0. The Mochi lane is MIT. P1-P4 keep them as two separate
works joined by a documented runtime interface: no source mixing, no shared
writes, no shared sessions. The GPL obligation covers only this fork.

P5 (single binary embedding libmbjs) is deferred; if taken, the combined
binary is GPL-3.0 with MIT notices preserved.

## Merge playbook

Pinned upstream base: `aeba55e4` (stepanusjanu19/LaravelCPP `master`,
2026-12-07). Verify with `git rev-parse upstream/master` after a fetch.

### Remotes

- `origin`    -> your fork (this repository)
- `upstream`  -> https://github.com/stepanusjanu19/LaravelCPP.git

`upstream` is already configured; a future update is one command:

```powershell
git fetch upstream
git merge --no-ff upstream/master
```

Never rebase, never force-push, never rewrite history.

### File ownership

Ours-only (upstream never creates these paths; auto-merge is trivial):
- `packages/mochi/**`
- `mochi/**` (none yet in this tree, reserved)
- `docs/**`
- `tools/mochi-stage.ps1`
- `config/mochi.json`
- `.gitattributes` (new root file)

Upstream-only (we never edit; let upstream win on conflict):
- `CMakeLists.txt`, `build.ps1`, `tools/vendor.ps1`, `laravelcpp.cpp`,
  `public/http_cli.cpp`, `bootstrap/app.cpp`, `bootstrap/helpers.cpp`,
  `config/app.cpp`, `routes/*`, `app/**`

Shared (3 files, 5 added lines total — the only conflict surface):
1. `laravelcpp.json` — one added line in `require`: `"mochi/bridge": "*"`.
2. `bootstrap/providers.cpp` — one added `#include` and one `push_back(...)`.
3. `.gitignore` — one added line: `storage/mochi/`.

### Conflict resolution for the three shared files

Keep hunks contiguous and blank-line separated. Do NOT use `merge=union`
(it breaks JSON and C++). When a conflict occurs, resolve by re-applying the
single added line in its original location:

`laravelcpp.json`:
```text
<<<<<<< ours
    "illuminate/server": "*",
    "mochi/bridge": "*"
=======
    "illuminate/server": "*",
    "illuminate/something-new": "*"
>>>>>>> theirs
```
Keep both added lines, preserving JSON comma placement.

`bootstrap/providers.cpp`:
```text
<<<<<<< ours
    providers.push_back(std::make_unique<App::Providers::RouteServiceProvider>(app));
    providers.push_back(std::make_unique<Mochi::Bridge::ServiceProvider>(app));
=======
    providers.push_back(std::make_unique<App::Providers::RouteServiceProvider>(app));
    providers.push_back(std::make_unique<App::Providers::NewProvider>(app));
>>>>>>> theirs
```
Keep both push_back lines; keep the `#include "Mochi/Bridge/ServiceProvider.h"`
at the top with the other includes.

`.gitignore`: keep both added lines.

After resolving: `git add <files>`, `git commit` (no `-m` reuse; write a merge
message), then run the verification below.

### Post-merge verification

1. Rebuild: `g++ -std=c++17 ...` (or `build.ps1` once pwsh is available).
2. `laravelcpp artisan route:list` -> must still list `GET /mochi/health`.
3. Disabled mode (`config/mochi.json` `enabled:false`) -> `/mochi/*` is 404.
4. Enabled mode with the lane up -> `/mochi/whoami` and `/mochi/echo` proxy.
5. Lane down -> `/mochi/*` returns 503 `bridge_unavailable`.
6. Mochi suite: `mbjs.exe -m scripts/test-framework.js` -> 1198/1198.
7. Bridge self-check: `mbjs.exe -m scripts/bridge-selfcheck.js` -> 23/23.

Report the same numbers as before the merge so drift is visible.

## Bidirectional bridge (P6)

LaravelCpp also exposes an inbound surface for the lane:

- `POST /mochi-inbound/whoami` -> `{"service":"laravelcpp","host":true}`
- `POST /mochi-inbound/echo` -> `{"echoed":<body>}`
- `POST /mochi-inbound/dispatch` -> accepts a bridge-v1 envelope, validates version/hop,
  dispatches to the host router, and returns a bridge-v1 response envelope.

The lane calls these via `createHostClient` in `mochi_modules/bridge/bridge.js` (same
envelope, same transport abstraction). Host -> lane still uses `LoopbackTransport`.

### Error codes

| code | HTTP | meaning |
|---|---|---|
| bad_envelope | 400 | envelope is not a JSON object |
| bad_version | 400 | unsupported bridge version |
| bad_signature | 401 | HMAC mismatch |
| bridge_unavailable | 503 | host->lane transport down |
| host_unavailable | 503 | lane->host transport down |
| lane_error | 500 | handler threw |
| loop_limit | 429 | max hop count exceeded (MAX_HOPS=4) |
| (404) | 404 | unknown route |

### Hop safety

Each traversal increments `hop`. A dispatch refuses when `hop > MAX_HOPS`, so a mutually
recursive host<->lane chain terminates with `loop_limit` instead of deadlocking.

### Running both lanes

Lane (native-module-capable binary):
```
cd E:\bcf\mochilara
E:\bcf\mochiberry\build_delta\mbjs.exe -m scripts/bridge-lane.js
```

Host:
```
cd E:\bcf\mochilara-cpp
.\laravelcpp.exe artisan serve --host=127.0.0.1 --port=8000
```

### Merge playbook notes

Inbound files are ours-only: `packages/mochi/bridge/**` (including the inbound routes in
`ServiceProvider.h`), `config/mochi.json`, `docs/**`. Core edits remain the same three
files (`laravelcpp.json`, `bootstrap/providers.cpp`, `.gitignore`); `config/mochi.json`
adds `inbound_prefix` and `max_hops` but is ours-only.

## Working binary and smoke test (P7)

The lane must be run with a binary that exports its MBJS_* symbols so the
native mochilara module can resolve them from the host image:
- Use `E:\bcf\mochiberry\build\mbjs.exe` (or `build_delta\mbjs.exe`).
- The default `build\mbjs.exe` shipped earlier did not export symbols
  (`--export-all-symbols` missing); copying the delta binary over it fixes it.
  Root cause: the prebuilt `build\mbjs.exe` was built without
  `-Wl,--export-all-symbols`, so `GetModuleHandleA(NULL)` could not resolve
  MBJS_* and `mbjs_call_module` failed with "initialization error".

Single command:
```
cd E:\bcf\mochilara-cpp
bash scripts/bridge-smoke.sh
```
It builds the host, runs the Mochi suite + bridge self-check, flips config,
starts both servers, checks host->lane and lane->host, and restores
`enabled:false` (even on failure).

## Merge rehearsal (P7)

Rehearsed `git merge upstream/master` in a scratch clone: core files merged as
documented, bridge routes still work, C++ build clean. Playbook confirmed:
only `bootstrap/providers.cpp`, `laravelcpp.json`, `.gitignore` are core edits;
everything else lives under `packages/mochi/` and `config/mochi.json`.

## P8 — real end-to-end feature: access decision

Flow (host -> lane -> host):
```
client -> LaravelCPP /mochi/access-demo?resource=...
  host builds RequestEnvelope (context: user.id, request.method/path/locale)
  host -> lane POST /__mochi/dispatch  (envelope, hop 0)
  lane /access-demo reads x-mochi-context header
  if (resource starts "private-" && user == "anonymous") -> 403 authentication required
  else lane -> host POST /mochi-inbound/dispatch (record lookup, hop 1)
  host /mochi-inbound/record returns host-owned record
  lane returns { allowed:true, resource, user, record }
  host applies: allowed -> 200 with lane body; rejected -> 403 with reason
```

Data crossing the boundary:
- Host->lane: method, path, query, headers, body, remote, context.user (id, remote), context.request (method, path, locale).
- Lane->host: record id/owner/value/resource (host-owned data the lane cannot own).
- Hop count increments each leg; MAX_HOPS=4 enforced both sides.

Measured bridge cost (Windows loopback, this machine only; not a portable benchmark):
- direct host route /mochi/access-direct: p50 4.61 ms, p95 33.61 ms, mean 9.80 ms, ~102 req/s
- bridged /mochi/access-demo (host->lane->host): p50 1531.68 ms, p95 1640.41 ms, mean 1560.14 ms, ~0.6 req/s
- delta mean: +1550.34 ms per request
- 200 requests each, measured with curl time_total.
