#pragma once

#include "Mochi/Bridge/Envelope.h"

namespace Mochi::Bridge {

/**
 * One way to reach the MochiLara lane.  P3 ships LoopbackTransport (a
 * Winsock HTTP client); a later P5 can add an in-process transport without
 * touching the provider, the middleware or the envelope.
 */
class Transport {
public:
    virtual ~Transport() = default;

    /** Send one envelope and return the lane's answer.  Throws on transport failure. */
    virtual ResponseEnvelope send(const RequestEnvelope& request) = 0;

    /** Human-readable endpoint, for `/mochi/health` and logs. */
    virtual std::string endpoint() const = 0;
};

}  // namespace Mochi::Bridge
