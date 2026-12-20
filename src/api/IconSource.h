#pragma once

// The icons of the GUI, for the playlist icon choice (docs/API.md, "Icons"): the curated set a playlist can have, the whole Bootstrap set, and the SVG of each.
// The device's is DeviceIcons.cpp (the icons embedded in the GUI); the development build of the service has a few.

#include <memory>
#include <string>
#include <vector>

namespace api {

class IconSource {
public:
    virtual ~IconSource() = default;
    // The icons a playlist can have, in the order the GUI's picker shows them.
    virtual std::vector<std::string> playlistIcons() = 0;
    // Every icon of the set, sorted.
    virtual std::vector<std::string> allIcons() = 0;
    // The SVG text of an icon; false when there is none by that name.
    virtual bool svg(const std::string &name, std::string &out) = 0;
};

std::shared_ptr<IconSource> makeIconSource();

}  // namespace api
