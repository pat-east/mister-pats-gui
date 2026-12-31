#include "api/ApiServer.h"

#include <algorithm>
#include <fstream>
#include <chrono>
#include <cstdlib>
#include <thread>

#define CPPHTTPLIB_THREAD_POOL_COUNT 4
#include "httplib.h"
#include "api/Events.h"
#include "api/Uploads.h"

namespace api {

struct ApiServer::Impl {
    httplib::Server server;
};

ApiServer::ApiServer(Api &api) : impl_(new Impl), api_(api) {
    httplib::Server &s = impl_->server;
    // Five workers: at most two of them can be held by event streams, one by an upload and one by a download, so requests still get answered.
    // Connections that wait for a worker are queued (a page of covers asks for many at once); beyond 64 they are closed.
    s.new_task_queue = [] { return new httplib::ThreadPool(5, 5, 64); };
    // The library's limit is one number for every route. It is set to the largest part of an upload; every other route is held to 64 KB below, before its body is read.
    s.set_payload_max_length(size_t(kMaxChunk) + 1024);
    s.set_read_timeout(10, 0);
    s.set_write_timeout(10, 0);
    s.set_keep_alive_max_count(20);
    s.set_keep_alive_timeout(1);   // an idle connection holds a worker, and others wait for it
    s.set_tcp_nodelay(true);
    // One path for every request. The library reads a body only after routing, so a request that carries one (POST, PUT, PATCH) is let through
    // the pre-routing step and answered by the catch-all handlers below, when its body (at most 64 KB) has arrived; everything else is answered here.
    auto fill = [](const httplib::Request &req, Request &in) {
        in.method = req.method;
        in.path = req.path;
        in.host = req.get_header_value("Host");
        in.authorization = req.get_header_value("Authorization");
        in.ifNoneMatch = req.get_header_value("If-None-Match");
        in.remote = req.remote_addr;
        in.body = req.body;
        for (const auto &p : req.params) in.query.insert({p.first, p.second});
    };
    auto send = [](const Response &out, httplib::Response &res) {
        if (out.delayMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(out.delayMs));
        res.status = out.status;
        for (const auto &h : out.headers) res.set_header(h.first, h.second);
        if (out.events) {   // an event stream: the connection stays open and each block is written as it comes
            std::shared_ptr<EventSubscription> sub = out.events;
            res.set_chunked_content_provider(out.contentType, [sub](size_t, httplib::DataSink &sink) {
                const std::string block = sub->next(20.0);
                if (block.empty()) { sink.done(); return true; }
                return sink.write(block.data(), block.size());
            });
            return;
        }
        if (!out.filePath.empty()) {   // a game file: httplib answers Range requests from the same provider
            std::shared_ptr<std::ifstream> in = std::make_shared<std::ifstream>(out.filePath, std::ios::binary);
            std::shared_ptr<void> hold = out.fileHold;
            res.set_content_provider(size_t(out.fileSize), out.contentType, [in, hold](size_t offset, size_t length, httplib::DataSink &sink) {
                char buffer[64 * 1024];
                in->clear();
                in->seekg(std::streamoff(offset));
                in->read(buffer, std::streamsize(std::min(length, sizeof buffer)));
                return in->gcount() > 0 && sink.write(buffer, size_t(in->gcount()));
            });
            return;
        }
        res.set_content(out.body, out.contentType);
    };
    auto answer = [this, fill, send](const httplib::Request &req, httplib::Response &res) {
        Request in;
        fill(req, in);
        send(api_.handle(in), res);
    };
    // A part of an upload: the bytes are read block by block while the handler runs, never into memory.
    auto upload = [this, fill, send](const httplib::Request &req, httplib::Response &res, const httplib::ContentReader &reader) {
        Request in;
        fill(req, in);
        in.uploadOffset = req.get_header_value("Upload-Offset");
        const std::string length = req.get_header_value("Content-Length");
        in.contentLength = length.empty() ? -1 : std::atoll(length.c_str());
        in.stream = [&reader](const std::function<bool(const char *, size_t)> &receive) {
            return reader([&](const char *data, size_t size) { return receive(data, size); });
        };
        send(api_.handle(in), res);
    };
    s.set_pre_routing_handler([answer](const httplib::Request &req, httplib::Response &res) {
        // 64 KB for everything but a settings archive (1 MB) and a box art picture (4 MB, a PUT of /games/{uid}/artworks/boxart).
        auto bodyLimit = [](const httplib::Request &r) -> long long {
            if (r.path == "/api/v1/gui/restore") return 1024 * 1024;
            if (r.method == "PUT" && r.path.compare(0, 14, "/api/v1/games/") == 0 && r.path.size() > 16 && r.path.compare(r.path.size() - 16, 16, "/artworks/boxart") == 0) return 4LL * 1024 * 1024;
            return 64 * 1024;
        };
        const bool body = req.method == "POST" || req.method == "PUT" || req.method == "PATCH";
        if (!body) { answer(req, res); return httplib::Server::HandlerResponse::Handled; }
        // Only an upload part may be larger than 64 KB, and only that route reads its body as a stream.
        const bool uploadPart = req.method == "PATCH" && req.path.compare(0, 16, "/api/v1/uploads/") == 0;
        if (!uploadPart) {
            const std::string length = req.get_header_value("Content-Length");
            if (length.empty() && !req.get_header_value("Transfer-Encoding").empty()) { res.status = 411; res.set_header("Connection", "close"); res.set_content("{\"status\":411,\"code\":\"length_required\",\"title\":\"Send a Content-Length\"}", "application/problem+json"); return httplib::Server::HandlerResponse::Handled; }
            if (!length.empty() && std::atoll(length.c_str()) > bodyLimit(req)) { res.status = 413; res.set_header("Connection", "close"); res.set_content("{\"status\":413,\"code\":\"too_large\",\"title\":\"The body is too large\"}", "application/problem+json"); return httplib::Server::HandlerResponse::Handled; }
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });
    s.Patch("/api/v1/uploads/[^/]+", upload);
    s.Post(".*", answer);
    s.Put(".*", answer);
    s.Patch(".*", answer);
    s.set_exception_handler([](const httplib::Request &, httplib::Response &res, std::exception_ptr) {
        const Response out = Api::problem(500, "internal", "Something went wrong inside the API");
        res.status = out.status;
        res.set_content(out.body, out.contentType);
    });
}

ApiServer::~ApiServer() { stop(); }

bool ApiServer::bind(int port, std::string &error) {
    if (impl_->server.bind_to_port("0.0.0.0", port)) return true;
    error = "Port " + std::to_string(port) + " is in use by another program.";
    return false;
}

void ApiServer::serve() { impl_->server.listen_after_bind(); }
void ApiServer::stop() { impl_->server.stop(); }

}  // namespace api
