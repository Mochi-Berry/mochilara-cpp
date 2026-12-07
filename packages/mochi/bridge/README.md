# mochi/bridge

bridge-v1 client for the MochiLara lane. Header-only.

Provides `Mochi::Bridge::{Contract, Envelope, Transport, LoopbackTransport,
ServiceProvider}` and `Mochi::Bridge::Middleware::ProxyToMochi`.

Enabled via `config/mochi.json` (`enabled: true`). The lane is a separate process.
