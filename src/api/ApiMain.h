#pragma once

// Entry point of `mister-gui --api-service [--config FILE] [--state-dir DIR]` (docs/API.md). The two options exist for development and tests; the
// device uses the defaults.

namespace api {

int apiServiceMain(int argc, char **argv) noexcept;

}  // namespace api
