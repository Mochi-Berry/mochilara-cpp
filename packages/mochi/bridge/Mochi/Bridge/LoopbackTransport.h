#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <string>
#include <chrono>

#include "Mochi/Bridge/Contract.h"
#include "Mochi/Bridge/Envelope.h"
#include "Mochi/Bridge/Signature.h"
#include "Mochi/Bridge/Transport.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

namespace Mochi::Bridge {

class LoopbackTransport : public Transport {
public:
    LoopbackTransport(std::string host, int port, std::string secret, int timeoutMs)
        : host_(std::move(host)), port_(port), secret_(std::move(secret)), timeoutMs_(timeoutMs) {}

    std::string endpoint() const override {
        return host_ + ":" + std::to_string(port_);
    }

    bool signed_() const { return !secret_.empty(); }

    ResponseEnvelope send(const RequestEnvelope& envelope) override {
        const std::string payload = envelope.toJson();
        std::string request = "POST " + DispatchPath + " HTTP/1.1\r\n";
        request += "Host: " + endpoint() + "\r\n";
        request += "Content-Type: application/json\r\n";
        request += "Accept: application/json\r\n";
        request += "Content-Length: " + std::to_string(payload.size()) + "\r\n";
        request += "Connection: close\r\n";
        request += VersionHeader + ": " + std::to_string(Version) + "\r\n";
        if (signed_()) {
            const std::string timestamp = std::to_string(static_cast<long long>(std::time(nullptr)));
            request += TimestampHeader + ": " + timestamp + "\r\n";
            request += SignatureHeader + ": " +
                       Signature::sign(secret_, timestamp, envelope.method, envelope.path, envelope.body) + "\r\n";
        }
        request += "\r\n";
        request += payload;

        const std::string raw = exchange(request);
        return ResponseEnvelope::parse(bodyOf(raw));
    }

private:
    static std::string bodyOf(const std::string& raw) {
        const auto separator = raw.find("\r\n\r\n");
        if (separator == std::string::npos) {
            throw std::runtime_error("bridge: malformed HTTP answer from the lane");
        }
        std::string head = raw.substr(0, separator);
        std::string body = raw.substr(separator + 4);

        const auto statusLineEnd = head.find("\r\n");
        const std::string statusLine = head.substr(0, statusLineEnd);
        const auto firstSpace = statusLine.find(' ');
        if (firstSpace == std::string::npos) throw std::runtime_error("bridge: bad status line from the lane");
        const int status = std::atoi(statusLine.c_str() + firstSpace + 1);
        if (status < 200 || status >= 300) {
            throw std::runtime_error("bridge: lane answered HTTP " + std::to_string(status));
        }

        const std::string lower = [&head] {
            std::string copy = head;
            for (char& c : copy) {
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            }
            return copy;
        }();
        const auto header = lower.find("\r\ncontent-length:");
        if (header != std::string::npos) {
            const auto valueStart = header + std::string("\r\ncontent-length:").size();
            const auto valueEnd = lower.find("\r\n", valueStart);
            const std::string value = lower.substr(valueStart, valueEnd == std::string::npos ? std::string::npos
                                                                                             : valueEnd - valueStart);
            const std::size_t length = static_cast<std::size_t>(std::atoll(value.c_str()));
            if (length < body.size()) body.resize(length);
        }
        return body;
    }

    std::string exchange(const std::string& request) {
#ifdef _WIN32
        ensureWinsock();

        SOCKET socketHandle = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (socketHandle == INVALID_SOCKET) throw std::runtime_error("bridge: socket() failed");

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(static_cast<u_short>(port_));
        address.sin_addr.s_addr = ::inet_addr(host_.c_str());
        if (address.sin_addr.s_addr == INADDR_NONE) {
            ::closesocket(socketHandle);
            throw std::runtime_error("bridge: host must be an IPv4 literal, got '" + host_ + "'");
        }

        const DWORD timeout = static_cast<DWORD>(timeoutMs_ > 0 ? timeoutMs_ : 5000);
        ::setsockopt(socketHandle, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        ::setsockopt(socketHandle, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));

        if (::connect(socketHandle, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
            const int error = ::WSAGetLastError();
            ::closesocket(socketHandle);
            throw std::runtime_error("bridge: cannot reach the lane at " + endpoint() + " (WSA error " +
                                     std::to_string(error) + ")");
        }

        std::size_t sent = 0;
        while (sent < request.size()) {
            const int written = ::send(socketHandle, request.data() + sent,
                                       static_cast<int>(request.size() - sent), 0);
            if (written <= 0) {
                ::closesocket(socketHandle);
                throw std::runtime_error("bridge: send() to the lane failed");
            }
            sent += static_cast<std::size_t>(written);
        }

        std::string raw;
        char buffer[8192];
        for (;;) {
            const int read = ::recv(socketHandle, buffer, sizeof(buffer), 0);
            if (read > 0) {
                raw.append(buffer, static_cast<std::size_t>(read));
                const auto sep = raw.find("\r\n\r\n");
                if (sep != std::string::npos) {
                    std::string head = raw.substr(0, sep);
                    std::string lower = head;
                    for (char& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
                    const auto h = lower.find("\r\ncontent-length:");
                    if (h != std::string::npos) {
                        const auto vs = h + std::string("\r\ncontent-length:").size();
                        const auto ve = lower.find("\r\n", vs);
                        const std::size_t len = static_cast<std::size_t>(std::atoll(lower.substr(vs, ve == std::string::npos ? std::string::npos : ve - vs).c_str()));
                        if (raw.size() >= sep + 4 + len) break;
                    }
                }
                continue;
            }
            break;  // 0 = closed, <0 = timeout/error after a complete answer
        }
        ::closesocket(socketHandle);
        if (raw.empty()) throw std::runtime_error("bridge: the lane closed without an answer");
        return raw;
#else
        (void)request;
        throw std::runtime_error("bridge: the MochiLara lane is Windows-only (Winsock2)");
#endif
    }

#ifdef _WIN32
    static void ensureWinsock() {
        static bool ready = false;
        if (ready) return;
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) throw std::runtime_error("bridge: WSAStartup failed");
        ready = true;
    }
#endif

    std::string host_;
    int port_;
    std::string secret_;
    int timeoutMs_;
};

}  // namespace Mochi::Bridge
