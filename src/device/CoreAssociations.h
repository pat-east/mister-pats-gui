#pragma once

#include <map>
#include <string>
#include <vector>

#include "CoreIndex.h"

// Which core plays a system, where the user has chosen one. Without a choice the system keeps the core the scan found for it.
//
// A choice is saved as the id of a core build (CoreIndex::Build::id, "_Console/GBA (DB9)") per system key, in one small file of our own.
// Saving the build, not the file, keeps the choice when an update replaces the file by a newer one; a build that is not installed
// any more is ignored and the system falls back to its own core.
class CoreAssociations {
public:
    explicit CoreAssociations(std::string file) : file_(std::move(file)) {}

    // Reads the file; a missing or unreadable one means no choices.
    void load();

    // The build id chosen for a system, empty when it plays with its own core.
    std::string chosen(const std::string &systemKey) const;

    // Chooses a build for a system, or goes back to the system's own core with an empty id. Saved at once; false when it could not be.
    bool choose(const std::string &systemKey, const std::string &buildId);

    // The core path to put in an MGL for a system: the chosen build when it is installed, `automatic` otherwise.
    std::string coreFor(const std::string &systemKey, const std::string &automatic,
                        const CoreIndex &cores, const std::vector<CoreIndex::Build> &builds) const;

private:
    bool save() const;

    std::string file_;
    std::map<std::string, std::string> choices_;   // normalised system key -> build id
};
