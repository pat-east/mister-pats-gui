#pragma once

// The one-time step for existing users (docs/MILESTONES.md, M1): the game list and the lists move into the database. Used by the flow in
// src/app/Migration.cpp, hosted like the first start (FirstRun::startMigration).

#include <cstddef>

namespace patsgui {

struct MigrationPlan {
    size_t systems = 0, games = 0, favorites = 0, recent = 0, playlists = 0;
};

class MigrationService {
public:
    enum class State { Idle, Running, Done, Failed };

    virtual ~MigrationService() = default;
    virtual bool available() const = 0;
    virtual MigrationPlan plan() const = 0;   // what will be taken over
    virtual void start() = 0;                 // returns at once; nothing happens while it runs
    virtual State update() = 0;               // polls; on Done the GUI already reads from the database
    virtual float progress() const = 0;       // 0..1 while Running
};

}  // namespace patsgui
