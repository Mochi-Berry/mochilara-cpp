#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Illuminate/Contracts/Http/Middleware.h"
#include "Illuminate/Http/Request.h"
#include "Illuminate/Http/Response.h"
#include "Illuminate/Support/Value.h"
#include "Mochi/Bridge/Envelope.h"
#include "Mochi/Bridge/Transport.h"

namespace Mochi::Bridge {

/**
 * Forwards one request to the MochiLara lane and returns its answer unchanged.
 *
 * It is a Middleware so a route group can attach it like any other, and it is
 * also callable directly (handleForward) — the provider's route handler uses
 * that form because App\Http\Kernel's constructor replaces the router's alias
 * table after providers boot, so an alias registered here would be dropped.
 */
class ProxyToMochi : public Illuminate::Contracts::Http::Middleware {
public:
    ProxyToMochi(std::shared_ptr<Transport> transport, std::string prefix, bool enabled)
        : transport_(std::move(transport)), prefix_(normalizePrefix(std::move(prefix))), enabled_(enabled) {}

    bool enabled() const { return enabled_; }
    const std::string& prefix() const { return prefix_; }

    Response handle(Request& request, Illuminate::Contracts::Http::Next next, const std::vector<std::string>& params = {}) override {
        (void)next;
        (void)params;
        return forward(request);
    }

    /** Map the harness path onto the lane path and proxy it. */
    Response forward(Request& request) {
        if (!enabled_) return nextUnavailable();
        const std::string path = lanePath(request);
        const std::string id = request.header("x-request-id", "");
        RequestEnvelope envelope = RequestEnvelope::from(request, path, id);
        try {
            return transport_->send(envelope).toResponse();
        } catch (const std::exception& exception) {
            return unavailable(std::string(exception.what()));
        }
    }

    /** Paths that miss every harness route, proxied whole (opt-in via config). */
    Response forwardRaw(Request& request) {
        if (!enabled_) return nextUnavailable();
        RequestEnvelope envelope = RequestEnvelope::from(request, request.path(), request.header("x-request-id", ""));
        try {
            return transport_->send(envelope).toResponse();
        } catch (const std::exception& exception) {
            return unavailable(std::string(exception.what()));
        }
    }

private:
    std::string lanePath(Request& request) {
        std::string path = request.path();
        if (path.rfind(prefix_, 0) == 0) {
            path = path.substr(prefix_.size());
            if (path.empty()) path = "/";
        }
        return path.empty() ? "/" : path;
    }

    static std::string normalizePrefix(std::string prefix) {
        if (prefix.empty()) return "/mochi";
        if (prefix.front() != '/') prefix = "/" + prefix;
        while (prefix.size() > 1 && prefix.back() == '/') prefix.pop_back();
        return prefix;
    }

    static Response unavailable(const std::string& message) {
        Value body = Value::object();
        body["error"] = "bridge_unavailable";
        body["message"] = message.empty() ? "the MochiLara lane is not reachable" : message;
        return Response::json(body, 503);
    }

    Response nextUnavailable() const {
        Value body = Value::object();
        body["error"] = "bridge_disabled";
        body["message"] = "the MochiLara lane is disabled (config/mochi.json, MOCHI_ENABLED)";
        return Response::json(body, 404);
    }

    std::shared_ptr<Transport> transport_;
    std::string prefix_;
    bool enabled_;
};

}  // namespace Mochi::Bridge
