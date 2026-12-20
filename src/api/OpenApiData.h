#pragma once

// docs/openapi.yaml as built in: the build turns the file into a byte array (tools/embed-openapi.py), and GET /api/v1/openapi.yaml serves it,
// so the contract a client reads is the one of the running build.

#include <string>

namespace api {

std::string embeddedOpenApi();

}  // namespace api
