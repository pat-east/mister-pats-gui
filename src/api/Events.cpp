#include "api/Events.h"

#include <algorithm>
#include <chrono>

namespace api {

EventSubscription::~EventSubscription() {
    if (hub_) hub_->forget(this);
}

void EventSubscription::push(const EventMessage &m) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (closed_) return;
    if (queue_.size() >= EventHub::kQueue) queue_.pop_front();
    queue_.push_back(m);
    wake_.notify_all();
}

std::string EventSubscription::next(double seconds) {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait_for(lock, std::chrono::milliseconds(long(seconds * 1000)), [this] { return closed_ || !queue_.empty(); });
    if (queue_.empty()) return closed_ ? std::string() : std::string(": keep-alive\n\n");
    std::string out;
    while (!queue_.empty()) {
        out += "event: " + queue_.front().name + "\ndata: " + queue_.front().data + "\n\n";
        queue_.pop_front();
    }
    return out;
}

void EventSubscription::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    closed_ = true;
    wake_.notify_all();
}

EventHub::~EventHub() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (EventSubscription *s : subs_) { s->hub_ = nullptr; s->close(); }
}

std::shared_ptr<EventSubscription> EventHub::subscribe() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (subs_.size() >= kMaxStreams) return nullptr;
    std::shared_ptr<EventSubscription> s(new EventSubscription(this));
    subs_.push_back(s.get());
    return s;
}

void EventHub::publish(const std::string &name, const std::string &data) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (EventSubscription *s : subs_) s->push({name, data});
}

size_t EventHub::subscribers() {
    std::lock_guard<std::mutex> lock(mutex_);
    return subs_.size();
}

void EventHub::forget(EventSubscription *s) {
    std::lock_guard<std::mutex> lock(mutex_);
    subs_.erase(std::remove(subs_.begin(), subs_.end(), s), subs_.end());
}

}  // namespace api
