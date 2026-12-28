#pragma once

// Small settings files that a user may also create, edit or remove by hand over SSH (api.txt, api-port.txt, kiosk.txt, systems.conf).
// With the database in use it holds their content (Storage.cpp registers itself here); their owners keep reading and writing the
// same text. A program without the database layer (the host build of the API service, small tests) has no store: the files count.

#include <string>

namespace keptfile {

struct Store {
    // Each returns false when this file is not kept in the database: the caller then works with the file itself.
    bool (*read)(const std::string &file, bool &exists, std::string &text);
    bool (*write)(const std::string &file, const std::string &text);
    bool (*remove)(const std::string &file);   // the caller removes the file as well: switched off means off on both sides
};

inline const Store *&store() {
    static const Store *registered = nullptr;
    return registered;
}

inline bool read(const std::string &file, bool &exists, std::string &text) { return store() && store()->read(file, exists, text); }
inline bool write(const std::string &file, const std::string &text) { return store() && store()->write(file, text); }
inline bool remove(const std::string &file) { return store() && store()->remove(file); }

}  // namespace keptfile
