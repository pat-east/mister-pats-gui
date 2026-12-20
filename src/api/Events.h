#pragma once

// GET /events: Server-Sent Events (docs/API.md, "Events"). A hub holds at most two subscribers; each has a small queue, so a slow client loses
// the oldest events and never holds memory. The service publishes a change when it sees one (Api::pollEvents); the HTTP server reads a
// subscription block by block and writes it to the open connection.

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace api {

class EventHub;

struct EventMessage {
    std::string name;   // status, scan, backup, playlists, bios, uploads
    std::string data;   // one line of JSON
};

// One open stream. Destroying it frees the place in the hub.
class EventSubscription {
public:
    ~EventSubscription();
    // The next events, as SSE text; waits up to `seconds`. After that time without an event the answer is a comment line (the keep-alive),
    // so a connection that went away is noticed when the write fails. Empty only when the subscription was closed.
    std::string next(double seconds);
    void close();

private:
    friend class EventHub;
    explicit EventSubscription(EventHub *hub) : hub_(hub) {}
    void push(const EventMessage &m);
    EventHub *hub_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<EventMessage> queue_;
    bool closed_ = false;
};

class EventHub {
public:
    static constexpr size_t kMaxStreams = 2;
    static constexpr size_t kQueue = 32;
    ~EventHub();
    // Null when two streams are open already.
    std::shared_ptr<EventSubscription> subscribe();
    void publish(const std::string &name, const std::string &data);
    size_t subscribers();

private:
    friend class EventSubscription;
    void forget(EventSubscription *s);
    std::mutex mutex_;
    std::deque<EventSubscription *> subs_;
};

}  // namespace api
