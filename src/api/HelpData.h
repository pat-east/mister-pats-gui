#pragma once

// docs/help/*.md as built in (tools/embed-help.py): short guides for people and for assistants (GET /api/v1/help, the MCP help tools).

#include <vector>

#include "api/ApiCore.h"

namespace api {

std::vector<HelpTopic> embeddedHelp();

}  // namespace api
