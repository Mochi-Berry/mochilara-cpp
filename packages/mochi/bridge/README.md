# mochi/bridge

bridge-v1 client for the MochiLara lane. Header-only.

Provides `Mochi::Bridge::{Contract, Envelope, Transport, LoopbackTransport,
ServiceProvider}` and `Mochi::Bridge::Middleware::ProxyToMochi`.

Bidirectional (P6): the host also exposes `/mochi-inbound/{whoami,echo,dispatch}`
for lane->host calls, with the same envelope and a hop limit (MAX_HOPS=4).

Enabled via `config/mochi.json` (`enabled`, `inbound_prefix`, `max_hops`).
