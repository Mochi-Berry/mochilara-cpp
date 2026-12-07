#pragma once

#include <memory>
#include <string>
#include <utility>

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
            const bool enabled = Illuminate::config("mochi.enabled", Value(false)).truthy();
            return std::any(std::make_shared<ProxyToMochi>(transport, prefix, enabled));
        });
    }

    void boot() override {
        const bool enabled = Illuminate::config("mochi.enabled", Value(false)).truthy();
        const std::string prefix = Illuminate::config("mochi.prefix", Value("/mochi")).toString();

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
    }
};

}  // namespace Mochi::Bridge
