#pragma once

#include <string>

// bridge-v1 — the interface between this LaravelCpp harness and the MochiLara
// lane.  The normative description lives in the Mochi repo at
// mochi_modules/bridge/contract/bridge-v1.json; these constants must match it
// (scripts/bridge-selfcheck.js asserts the same values from the other side).
namespace Mochi::Bridge {

inline constexpr int Version = 1;

inline const std::string DispatchPath = "/__mochi/dispatch";
inline const std::string HealthPath = "/__mochi/health";

inline const std::string VersionHeader = "x-mochi-bridge";
inline const std::string TimestampHeader = "x-mochi-timestamp";
inline const std::string SignatureHeader = "x-mochi-signature";

inline const std::string DefaultHost = "127.0.0.1";
inline constexpr int DefaultPort = 18724;
inline const std::string DefaultSecretEnv = "MOCHI_BRIDGE_SECRET";

inline constexpr int MaxHops = 4;

inline const std::string InboundPrefix = "/mochi-inbound";
inline const std::string InboundDispatchPath = "/mochi-inbound/dispatch";

}  // namespace Mochi::Bridge
