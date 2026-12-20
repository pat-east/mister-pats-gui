#pragma once

// A small JSON writer for the API's answers (the reader is MiniJson). Builds a string; commas and quotes are handled here, so a handler only
// names keys and values. Strings are escaped as JSON requires and stay UTF-8.

#include <string>
#include <vector>

namespace api {

class JsonWriter {
public:
    JsonWriter &beginObject();
    JsonWriter &endObject();
    JsonWriter &beginArray();
    JsonWriter &endArray();
    JsonWriter &key(const std::string &name);   // inside an object, before the value
    JsonWriter &value(const std::string &text);
    JsonWriter &value(const char *text) { return value(std::string(text)); }
    JsonWriter &value(bool on);
    JsonWriter &value(long number);
    JsonWriter &value(long long number);   // sizes: long is 32 bits on the MiSTer
    JsonWriter &value(int number) { return value(long(number)); }
    JsonWriter &null();
    JsonWriter &raw(const std::string &json);   // an already written JSON value, inserted as it is
    const std::string &str() const { return out_; }

    static std::string escape(const std::string &text);

private:
    void separator();
    std::string out_;
    std::vector<bool> first_;   // per open container: nothing written into it yet
    bool afterKey_ = false;
};

}  // namespace api
