#pragma once

#include <map>
#include <stdexcept>
#include <string>

#include "Illuminate/Http/Request.h"
#include "Illuminate/Http/Response.h"
#include "Illuminate/Support/Value.h"
#include "Mochi/Bridge/Contract.h"

namespace Mochi::Bridge {

using Illuminate::Http::Request;
using Illuminate::Http::Response;
using Illuminate::Support::Value;

inline std::string urlEncode(const std::string& input) {
    static const char* digits = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : input) {
        const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += digits[(c >> 4) & 0x0F];
            out += digits[c & 0x0F];
        }
    }
    return out;
}

/** The request half of bridge-v1. */
struct RequestEnvelope {
    int v = Version;
    std::string id;
    std::string method = "GET";
    std::string path = "/";
    std::string query;
    std::map<std::string, std::string> headers;
    std::string body;
    std::string remote = "127.0.0.1";
    Value context = Value::object();

    /**
     * Snapshot a framework request.  `path` is explicit because the harness
     * strips its own mount prefix before the lane sees the path.
     */
    static RequestEnvelope from(Request& request, std::string path, std::string id) {
        RequestEnvelope envelope;
        envelope.id = std::move(id);
        envelope.method = request.method();
        envelope.path = path.empty() ? "/" : std::move(path);
        envelope.headers = request.headers();
        envelope.body = request.body();
        envelope.remote = request.ip();
        envelope.context = Value::object();
        Value user = Value::object();
        user["id"] = request.header("x-user", "anonymous");
        user["remote"] = request.ip();
        envelope.context["user"] = user;
        Value req = Value::object();
        req["method"] = request.method();
        req["path"] = request.path();
        req["locale"] = request.header("accept-language", "en");
        envelope.context["request"] = req;

        std::string query;
        for (const auto& entry : request.queryData().entries()) {
            if (!query.empty()) query += '&';
            query += urlEncode(entry.first) + "=" + urlEncode(entry.second.toString());
        }
        envelope.query = query;
        return envelope;
    }

    Value toValue() const {
        Value value = Value::object();
        value["v"] = v;
        value["id"] = id;
        value["method"] = method;
        value["path"] = path;
        value["query"] = query;
        Value headerValue = Value::object();
        for (const auto& entry : headers) headerValue[entry.first] = entry.second;
        value["headers"] = headerValue;
        value["body"] = body;
        value["remote"] = remote;
        value["context"] = context;
        return value;
    }

    std::string toJson() const { return toValue().dump(); }
};

/** The response half of bridge-v1. */
struct ResponseEnvelope {
    int v = Version;
    std::string id;
    int status = 200;
    std::map<std::string, std::string> headers;
    std::string body;

    static ResponseEnvelope parse(const std::string& json) {
        const Value value = Value::parse(json);
        if (!value.isObject()) throw std::runtime_error("bridge: response envelope is not an object");
        if (!value.has("v")) throw std::runtime_error("bridge: response envelope has no version");
        if (value["v"].asInt() != Version) {
            throw std::runtime_error("bridge: unsupported response version " + value["v"].toString());
        }
        ResponseEnvelope envelope;
        envelope.v = Version;
        envelope.id = value.has("id") ? value["id"].toString() : "";
        envelope.status = value.has("status") ? static_cast<int>(value["status"].asInt()) : 200;
        envelope.body = value.has("body") ? value["body"].toString() : "";
        if (value.has("headers") && value["headers"].isObject()) {
            for (const auto& entry : value["headers"].entries()) {
                envelope.headers[entry.first] = entry.second.toString();
            }
        }
        return envelope;
    }

    Response toResponse() const {
        Response response(body, status);
        for (const auto& entry : headers) response.headers[entry.first] = entry.second;
        return response;
    }
};

}  // namespace Mochi::Bridge
