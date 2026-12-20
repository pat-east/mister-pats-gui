#pragma once

// The HTTP side: cpp-httplib (third_party/httplib, MIT) in front of Api. Two workers and a short queue, a 64 KB body, ten second timeouts
// (docs/API.md, "Security" and "Memory"). Every request goes through one pre-routing handler into Api::handle, so no route is known here.

#include <memory>
#include <string>

#include "api/ApiCore.h"

namespace api {

class ApiServer {
public:
    explicit ApiServer(Api &api);
    ~ApiServer();
    // Opens the port on all interfaces. false: it could not be opened; `error` says so in words.
    bool bind(int port, std::string &error);
    // Serves until stop(); returns when stopped. Call from its own thread.
    void serve();
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Api &api_;
};

}  // namespace api
