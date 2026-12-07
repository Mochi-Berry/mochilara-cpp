#pragma once

#include <memory>
#include <string>
#include <utility>
#include <map>

#include "Illuminate/Contracts/Http/Kernel.h"
#include "Illuminate/Foundation/Application.h"
#include "Illuminate/Http/Request.h"
#include "Illuminate/Http/Response.h"
#include "Illuminate/Http/Exceptions/HttpException.h"
#include "Illuminate/Http/JsonResponse.h"
#include "Illuminate/Routing/Router.h"
#include "Illuminate/Support/ServiceProvider.h"
#include <fstream>
#include <iterator>
#include "Illuminate/Support/Value.h"
#include "Mochi/Bridge/Contract.h"
#include "Mochi/Bridge/Envelope.h"
#include "Mochi/Bridge/LoopbackTransport.h"
#include "Mochi/Bridge/Middleware/ProxyToMochi.h"
#include "Mochi/Bridge/Transport.h"

namespace Mochi::Bridge {

using Illuminate::Support::Value;

class ServiceProvider : public Illuminate::Support::ServiceProvider {
public:
    using Illuminate::Support::ServiceProvider::ServiceProvider;

    void registerProvider() override {
        // Load config/mochi.json without touching bootstrap/app.cpp.
        {
            std::ifstream stream(app_.basePath("config/mochi.json"));
            if (stream) {
                std::string content((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
                try {
                    app_.config().set("mochi", Illuminate::Support::Value::parse(content));
                } catch (...) {
                    // Keep defaults below.
                }
            }
        }
        app_.container().singleton("Mochi\\Bridge\\Transport", [this](Illuminate::Container& container) -> std::any {
            (void)container;
            const std::string host = Illuminate::config("mochi.host", Value("127.0.0.1")).toString();
            const int port = static_cast<int>(Illuminate::config("mochi.port", Value(18723)).asInt());
            const std::string secret = Illuminate::config("mochi.secret", Value("")).toString();
            const int timeout = static_cast<int>(Illuminate::config("mochi.timeout", Value(5000)).asInt());
            return std::any(std::shared_ptr<Transport>(std::make_shared<LoopbackTransport>(host, port, secret, timeout)));
        });
        app_.container().singleton("Mochi\\Bridge\\ProxyToMochi", [this](Illuminate::Container& container) -> std::any {
            const auto transportAny = container.makeAny("Mochi\\Bridge\\Transport");
            const std::shared_ptr<Transport> transport = std::any_cast<std::shared_ptr<Transport>>(transportAny);
            const std::string prefix = Illuminate::config("mochi.prefix", Value("/mochi")).toString();
        const std::string inboundPrefix = Illuminate::config("mochi.inbound_prefix", Value(InboundPrefix)).toString();
        const int maxHops = static_cast<int>(Illuminate::config("mochi.max_hops", Value(MaxHops)).asInt());
            const bool enabled = Illuminate::config("mochi.enabled", Value(false)).truthy();
            return std::any(std::make_shared<ProxyToMochi>(transport, prefix, enabled));
        });
    }

    void boot() override {
        const bool enabled = Illuminate::config("mochi.enabled", Value(false)).truthy();
        const std::string prefix = Illuminate::config("mochi.prefix", Value("/mochi")).toString();
        const std::string inboundPrefix = Illuminate::config("mochi.inbound_prefix", Value(InboundPrefix)).toString();
        const int maxHops = static_cast<int>(Illuminate::config("mochi.max_hops", Value(MaxHops)).asInt());

        auto& router = app_.router();

        router.get(prefix + "/health", [this](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            (void)request;
            Value body = Value::object();
            body["bridge"] = "v1";
            body["enabled"] = Illuminate::config("mochi.enabled", Value(false)).truthy();
            body["endpoint"] = Illuminate::config("mochi.host", Value("127.0.0.1")).toString() + ":" +
                               std::to_string(Illuminate::config("mochi.port", Value(18723)).asInt());
            body["version"] = Version;
            return Illuminate::Http::JsonResponse(body, 200);
        });

        if (enabled) {
            router.fallback([this, prefix](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
                if (request.path().rfind(prefix, 0) != 0) {
                    throw Illuminate::Http::Exceptions::NotFoundHttpException("not found");
                }
                const auto proxyAny = app_.container().makeAny("Mochi\\Bridge\\ProxyToMochi");
                const auto proxy = std::any_cast<std::shared_ptr<ProxyToMochi>>(proxyAny);
                return proxy->forward(request);
            });
        }

        // Inbound (lane -> host) conformance/demo surface.
        router.post(inboundPrefix + "/whoami", [](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            (void)request;
            Value body = Value::object();
            body["service"] = "laravelcpp";
            body["host"] = true;
            return Illuminate::Http::JsonResponse(body, 200);
        });

        router.post(inboundPrefix + "/echo", [](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            Value body = Value::object();
            body["echoed"] = request.body();
            return Illuminate::Http::JsonResponse(body, 200);
        });

        router.post(inboundPrefix + "/dispatch", [this, maxHops](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            const std::string raw = request.body();
            std::string id;
            Value env;
            try { env = Value::parse(raw); } catch (...) {
                Value err = Value::object();
                err["v"] = Version; err["id"] = id; err["status"] = 400;
                Value h = Value::object(); h["content-type"] = "application/json; charset=utf-8";
                err["headers"] = h;
                Value b = Value::object(); b["error"] = "bad_envelope"; b["message"] = "envelope must be a JSON object";
                err["body"] = b.dump(); err["hop"] = 0;
                return Illuminate::Http::JsonResponse(err, 400);
            }
            if (!env.isObject()) {
                Value err = Value::object();
                err["v"] = Version; err["id"] = id; err["status"] = 400;
                Value h = Value::object(); h["content-type"] = "application/json; charset=utf-8";
                err["headers"] = h;
                Value b = Value::object(); b["error"] = "bad_envelope"; b["message"] = "envelope must be a JSON object";
                err["body"] = b.dump(); err["hop"] = 0;
                return Illuminate::Http::JsonResponse(err, 400);
            }
            id = env.has("id") ? env["id"].toString() : "";
            const int v = env.has("v") ? static_cast<int>(env["v"].asInt()) : 0;
            const int hop = env.has("hop") ? static_cast<int>(env["hop"].asInt()) : 0;
            if (v != Version) {
                Value err = Value::object();
                err["v"] = Version; err["id"] = id; err["status"] = 400;
                Value h = Value::object(); h["content-type"] = "application/json; charset=utf-8";
                err["headers"] = h;
                Value b = Value::object(); b["error"] = "bad_version"; b["message"] = "unsupported bridge version: " + std::to_string(v);
                err["body"] = b.dump(); err["hop"] = hop;
                return Illuminate::Http::JsonResponse(err, 400);
            }
            if (hop > maxHops) {
                Value err = Value::object();
                err["v"] = Version; err["id"] = id; err["status"] = 429;
                Value h = Value::object(); h["content-type"] = "application/json; charset=utf-8";
                err["headers"] = h;
                Value b = Value::object(); b["error"] = "loop_limit"; b["message"] = "max hop count exceeded";
                err["body"] = b.dump(); err["hop"] = hop;
                return Illuminate::Http::JsonResponse(err, 429);
            }
            std::string method = env.has("method") ? env["method"].toString() : "GET";
            for (char& c : method) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            std::string path = env.has("path") ? env["path"].toString() : "/";
            if (path.empty()) path = "/";
            std::string query = env.has("query") ? env["query"].toString() : "";
            std::string body = env.has("body") ? env["body"].toString() : "";
            std::string remote = env.has("remote") ? env["remote"].toString() : "127.0.0.1";
            std::map<std::string, std::string> headers;
            if (env.has("headers") && env["headers"].isObject()) {
                for (const auto& entry : env["headers"].entries()) headers[entry.first] = entry.second.toString();
            }
            if (env.has("context")) {
                headers["x-mochi-context"] = env["context"].dump();
            }
            Illuminate::Http::Request inner = Illuminate::Http::Request::fromHttp(method, path + (query.empty() ? "" : "?" + query), headers, body, remote);
            try {
                Illuminate::Http::Response innerResp = app_.router().dispatch(inner);
                Value out = Value::object();
                out["v"] = Version; out["id"] = id; out["status"] = innerResp.status;
                Value ho = Value::object();
                for (const auto& entry : innerResp.headers) ho[entry.first] = entry.second;
                out["headers"] = ho;
                out["body"] = innerResp.body;
                out["hop"] = hop + 1;
                return Illuminate::Http::JsonResponse(out, 200);
            } catch (const std::exception& exception) {
                Value err = Value::object();
                err["v"] = Version; err["id"] = id; err["status"] = 500;
                Value h = Value::object(); h["content-type"] = "application/json; charset=utf-8";
                err["headers"] = h;
                Value b = Value::object(); b["error"] = "lane_error"; b["message"] = exception.what();
                err["body"] = b.dump(); err["hop"] = hop;
                return Illuminate::Http::JsonResponse(err, 500);
            }
        });

        // P8 demo: host asks the lane whether a request is allowed, lane calls
        // back into the host for a record lookup (host -> lane -> host).
        router.get(prefix + "/access-direct", [](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            Value body = Value::object();
            body["allowed"] = true;
            body["source"] = "host-direct";
            body["path"] = request.path();
            return Illuminate::Http::JsonResponse(body, 200);
        });

        router.get(prefix + "/access-demo", [this](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            const auto transportAny = app_.container().makeAny("Mochi\\Bridge\\Transport");
            const auto transport = std::any_cast<std::shared_ptr<Transport>>(transportAny);
            static int demoCounter = 0;
            std::string id = request.header("x-request-id", "");
            if (id.empty()) id = "demo-" + std::to_string(++demoCounter);
            RequestEnvelope envelope = RequestEnvelope::from(request, "/access-demo", id);
            try {
                ResponseEnvelope response = transport->send(envelope);
                Value parsed = Value::parse(response.body);
                if (parsed.isObject() && parsed.has("allowed") && !parsed["allowed"].truthy()) {
                    std::string reason = parsed.has("reason") ? parsed["reason"].toString() : "rejected by lane";
                    Value body = Value::object();
                    body["allowed"] = false;
                    body["reason"] = reason;
                    return Illuminate::Http::JsonResponse(body, 403);
                }
                return response.toResponse();
            } catch (const std::exception& exception) {
                Value body = Value::object();
                body["error"] = "bridge_unavailable";
                body["message"] = exception.what();
                return Illuminate::Http::JsonResponse(body, 503);
            }
        });

        router.get(inboundPrefix + "/record", [](Illuminate::Http::Request& request) -> Illuminate::Http::Response {
            Value body = Value::object();
            std::string resource = "public";
            for (const auto& entry : request.queryData().entries()) {
                if (entry.first == "resource") resource = entry.second.toString();
            }
            body["id"] = "rec-1";
            body["owner"] = "host";
            body["value"] = "host-owned record";
            body["resource"] = resource;
            return Illuminate::Http::JsonResponse(body, 200);
        });

    }
};

}  // namespace Mochi::Bridge
