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
