# LaravelCpp

A Laravel-style PHP framework **rewritten in C++17**. It follows the official Laravel
[installation guide](https://laravel.com/docs/installation) structure — installer, `.env` configuration,
migrations, seeders, service providers, HTTP kernel, middleware, routing, Eloquent-style models and a
Blade-compatible view engine — compiled into **one native binary called `laravelcpp`**.

The UI is Laravel-flavoured (dark, brand red, hero + cards) but implemented as **LaravelCpp**.

## How you run it (the `php artisan` equivalent)

In PHP you type `php artisan serve`. Here you type **`laravelcpp artisan serve`**: the first word is the
runtime binary, `artisan` is the command group, then the command itself.

Everything is bundled inside the project folder. The `laravelcpp` binary lives next to `app/`, `routes/`,
`resources/`, so **nothing is installed into your environment and nothing is added to PATH**.

```powershell
# build the single binary inside the project (once, and after C++ changes)
.\build.ps1

# run artisan commands from the project directory
laravelcpp artisan serve           # cmd / Windows Terminal
.\laravelcpp artisan serve          # PowerShell (needs .\ because pwsh skips the cwd)
.\serve.ps1                         # helper: build + serve
```

From `cmd.exe`, the bundled `artisan.cmd` also lets you type `artisan serve` directly.

## Create a new project

```powershell
cd C:\file_my\learn\mini_laravel
.\laravelcpp new ..\my-app          # or: laravelcpp new C:\projects\my-app
cd ..\my-app
.\build.ps1
laravelcpp artisan serve
```

The generated folder gets its own `laravelcpp` binary, `laravelcpp.json`, routes, views and `.env`.
Engine packages are **not** copied: they are fetched from the private registry on first build.

## Composer-style packages (C++)

The framework is no longer a single `framework/` folder. It is split into
Composer-style packages kept in the private registry repo
[`stepanusjanu19/laravelcpp-packages`](https://github.com/stepanusjanu19/laravelcpp-packages)
(one `illuminate/*` directory per component, each with its own `package.json`
and `require` list). The application declares what it needs in `laravelcpp.json`
(the `composer.json` equivalent):

```json
{
  "repositories": [
    {
      "type": "url",
      "url": "https://raw.githubusercontent.com/stepanusjanu19/laravelcpp-packages-dist/main",
      "sha256": "<sha256 of packages.json>"
    }
  ],
  "require": {
    "illuminate/foundation": "*",
    "illuminate/http": "*",
    "illuminate/server": "*"
  }
}
```

The `url` repository needs **no GitHub token**: it is a public static host (here,
a public dist repo on raw.githubusercontent.com) serving `packages.json` plus
`dist/<vendor>/<name>.zip`. Every zip is verified against the `sha256` recorded
in the index, and the index itself is verified against the `sha256` pinned in
`laravelcpp.json`, so a tampered or corrupted download aborts the install.
Setting `LARAVELCPP_REGISTRY_SECRET` (and publishing `packages.json.sig` from
`tools/build-index.ps1`) adds an HMAC-SHA256 signature check on the index.

`tools/vendor.ps1` resolves the dependency graph and copies the packages into
`vendor/`, generating `vendor/autoload.h` (the C++ equivalent of
`vendor/autoload.php`) and `vendor/packages.cmake` (include paths for CMake).
`build.ps1` runs it automatically when `laravelcpp.json` changes.

Package lookup order: a local `packages/<vendor>/<name>` directory wins; otherwise
the package is fetched from the first working repository in `repositories`.
Supported repository types:

- `url` — tokenless static host serving `packages.json` + `dist/*.zip` (recommended).
- `github` / `vcs` — GitHub zipball; a **private** repo needs `GITHUB_TOKEN` or
  `gh auth token`, a public one needs nothing.

```powershell
# artisan equivalents (no token needed for a public url registry)
laravelcpp artisan vendor:install   # resolve + install packages into vendor/
laravelcpp artisan vendor:update    # force refresh (clears cache, re-downloads)
laravelcpp artisan vendor:list      # show installed packages

# or run the resolver directly
pwsh -NoProfile -File .\tools\vendor.ps1 [-Force]
```

To publish a package change, edit it in the registry repo, rerun
`tools/build-index.ps1` there, commit and push `main`. Consumers pick it up on the
next vendor run.

The HTTP engine itself lives in `illuminate/server` (native socket server) and
`illuminate/http` (request/response), both required by `illuminate/foundation`
and the app.

## Requirements

- Windows with PowerShell 7 (or any OS with a C++17 compiler)
- `g++` (MinGW UCRT64 / MSYS2) or CMake 3.16+
- No PHP, Composer, Node or Docker

## Everyday workflow

| Step | Command (from the project folder) |
|---|---|
| Start dev server | `laravelcpp artisan serve` / `.\laravelcpp artisan serve` |
| Custom port | `laravelcpp artisan serve --host=0.0.0.0 --port=8080` |
| Rebuild after C++ changes | `.\build.ps1` then restart the server |
| View/CSS change only | refresh the browser (no rebuild) |
| Create controller | `laravelcpp artisan make:controller ReportController` |
| Create model | `laravelcpp artisan make:model Invoice` |
| Create middleware | `laravelcpp artisan make:middleware EnsureTokenIsValid` |
| Database | `laravelcpp artisan migrate`, `migrate:fresh --seed`, `migrate:status`, `migrate:rollback`, `db:seed` |
| Inspect app | `laravelcpp artisan about`, `route:list`, `config:show`, `key:generate` |
| One-shot request | `laravelcpp http GET /api/health` |

> PowerShell does not search the current directory implicitly, so use `.\laravelcpp` there. In `cmd.exe`
> the bare name works because `laravelcpp.exe` is in the project folder.

## Command reference

```
laravelcpp list                 List all commands
laravelcpp new <name>           Create a new application
laravelcpp artisan <cmd>        Run an Artisan command
laravelcpp <cmd>                Artisan shorthand (same as `laravelcpp artisan <cmd>`)
laravelcpp http <METHOD> <PATH> [BODY|-] [HEADER:VALUE ...]
laravelcpp --version            Show version
```

## Directory structure (Laravel → LaravelCpp)

```
packages/illuminate/   ← framework packages (Composer-style, one per component)
vendor/                ← generated by tools/vendor.ps1 (autoload.h, packages.cmake)
app/
  Console/Kernel.h                 artisan commands
  Exceptions/Handler.h             404 / 422 / 500 rendering
  Http/
    Controllers/                   web + Api controllers
    Kernel.h                       global middleware, groups, aliases
    Middleware/                    15 default Laravel middleware
    Requests/StoreUserRequest.h    form request validation
  Models/User.h                    Eloquent-style model
  Providers/                       AppServiceProvider, RouteServiceProvider
  Services/GreetingService.h
bootstrap/                         app bootstrap, providers, helpers
config/app.cpp                     config repository (dot notation)
database/                          migrations, seeders, JSON database
framework/Illuminate/              Foundation, Container, Contracts, Routing,
                                   Pipeline, Http, View, Database, Auth,
                                   Validation, Config, Support
public/http_cli.cpp                HTTP front controller (used by `laravelcpp http`)
public/assets/app.css              LaravelCpp UI theme
resources/views/                   Blade-style templates (*.html)
routes/web.cpp, routes/api.cpp     route registration
storage/framework/                 sessions, cache, logs
laravelcpp.cpp                     single binary: installer + artisan + http dispatcher
build.ps1 / serve.ps1
```

## Laravel mapping

| Laravel | LaravelCpp |
|---|---|
| `php artisan serve` | `laravelcpp artisan serve` |
| `laravel new` | `laravelcpp new` |
| `.env` + `config/*.php` | `.env` + `config/app.cpp` |
| `public/index.php` | `public/http_cli.cpp` |
| `bootstrap/app.php` | `bootstrap/app.cpp` |
| `app/Http/Kernel.php` | `app/Http/Kernel.h` |
| `routes/web.php` / `api.php` | `routes/web.cpp` / `api.cpp` |
| `php artisan migrate` | `laravelcpp artisan migrate` |
| `php artisan make:*` | `laravelcpp artisan make:controller` / `model` / `middleware` |
| `resources/views/*.blade.php` | `resources/views/*.html` (same directives) |
| Eloquent / SQLite/MySQL | Model + query builder over JSON driver |

## Views

The Blade-style engine supports `{{ }}`, `{!! !!}`, `@if/@elseif/@else/@endif`,
`@unless`, `@foreach`, `@forelse/@empty`, `@include`, `@extends`, `@section`, `@yield`,
`@csrf`, `@method`, `@json`, plus helpers `config()`, `old()`, `csrf_token()`, `route()`,
`url()`, `request_path()`, `auth_check()`, `count()`, `strtoupper()`, `substr()`, `implode()`.

## Routes

```
GET     /                     welcome
GET     /about                framework map
GET     /login                login form
POST    /login                login attempt
POST    /logout               logout
GET     /dashboard            auth-protected dashboard
GET     /users                users index
GET     /users/create         create form
POST    /users                store (validated)
GET     /users/{user}         show
GET     /users/{user}/edit    edit
PUT     /users/{user}         update
DELETE  /users/{user}         destroy
GET     /api/health           JSON health
GET     /api/users            JSON list
POST    /api/users            JSON store
GET     /api/users/{user}     JSON show (bearer)
PUT     /api/users/{user}     JSON update (bearer)
DELETE  /api/users/{user}     JSON destroy (bearer)
```

## Seeded accounts

| Email | Password | Bearer token |
|---|---|---|
| budi@example.com | secret123 | token-budi |
| siti@example.com | secret456 | token-siti |

API example:

```powershell
Invoke-RestMethod http://localhost:8000/api/users
Invoke-RestMethod http://localhost:8000/api/users/1 -Headers @{ Authorization = "Bearer token-budi" }
```

## Manual build

```powershell
g++ -std=c++17 -I. -Iframework -o laravelcpp.build laravelcpp.cpp public/http_cli.cpp bootstrap/app.cpp bootstrap/providers.cpp bootstrap/helpers.cpp config/app.cpp routes/web.cpp routes/api.cpp -lws2_32
Copy-Item laravelcpp.build laravelcpp
```

Or CMake: `cmake -B build -S . && cmake --build build --config Release`.

## Reset

```powershell
laravelcpp artisan migrate:fresh --seed
```

---

## Mochi-Berry fork notes

This repository is a **fork of `stepanusjanu19/LaravelCPP`** pinned at commit
`aeba55e4` (2026-12-07). It carries the `mochi/bridge` package, the merge
playbook (`docs/mochi-integration.md`), and the `laravelcpp-integration`
branch that implements the two-way bridge with MochiLara.

- The JavaScript half of the bridge lives in
  [Mochi-Berry/mochilara](https://github.com/Mochi-Berry/mochilara).
- License: GPL-3.0 (inherited from upstream).
