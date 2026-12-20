#include "api/JsonWriter.h"

#include <cstdio>

namespace api {

std::string JsonWriter::escape(const std::string &text) {
    std::string out;
    out.reserve(text.size() + 2);
    for (unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char buffer[8]; std::snprintf(buffer, sizeof buffer, "\\u%04x", c); out += buffer; }
                else out += char(c);
        }
    }
    return out;
}

void JsonWriter::separator() {
    if (afterKey_) { afterKey_ = false; return; }
    if (first_.empty()) return;
    if (!first_.back()) out_ += ',';
    first_.back() = false;
}

JsonWriter &JsonWriter::beginObject() { separator(); out_ += '{'; first_.push_back(true); return *this; }
JsonWriter &JsonWriter::endObject() { out_ += '}'; if (!first_.empty()) first_.pop_back(); return *this; }
JsonWriter &JsonWriter::beginArray() { separator(); out_ += '['; first_.push_back(true); return *this; }
JsonWriter &JsonWriter::endArray() { out_ += ']'; if (!first_.empty()) first_.pop_back(); return *this; }

JsonWriter &JsonWriter::key(const std::string &name) {
    separator();
    out_ += '"' + escape(name) + "\":";
    afterKey_ = true;
    return *this;
}

JsonWriter &JsonWriter::value(const std::string &text) { separator(); out_ += '"' + escape(text) + '"'; return *this; }
JsonWriter &JsonWriter::value(bool on) { separator(); out_ += on ? "true" : "false"; return *this; }
JsonWriter &JsonWriter::value(long long number) { separator(); out_ += std::to_string(number); return *this; }
JsonWriter &JsonWriter::value(long number) { separator(); out_ += std::to_string(number); return *this; }
JsonWriter &JsonWriter::raw(const std::string &json) { separator(); out_ += json; return *this; }
JsonWriter &JsonWriter::null() { separator(); out_ += "null"; return *this; }

}  // namespace api
