#pragma once

// The schema, as numbered steps (docs/DATABASE.md, section 7). The number of a step is the schema version it leads to. While the database is
// only reachable through the developer switch a step may still be changed; delete the database then.

namespace db {

struct Migration {
    int version;
    const char *id;
    const char *sql;
};

extern const Migration kMigrations[];
extern const int kMigrationCount;

}  // namespace db
