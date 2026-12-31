#pragma once

// The schema, as numbered steps (docs/DATABASE.md, section 7). The number of a step is the schema version it leads to.

namespace db {

struct Migration {
    int version;
    const char *id;
    const char *sql;
};

extern const Migration kMigrations[];
extern const int kMigrationCount;
// A file below this revision is not migrated: it is renamed aside and a new one is built.
extern const int kOldestSchemaVersion;

}  // namespace db
