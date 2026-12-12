// SLC Engine - is Claude connected? The MCP server writes a small "heartbeat" file every
// two seconds (and after every tool call); the editor and the launcher read them.
//   <settings folder>/mcp/<process id>.json
#pragma once
#include <string>

namespace mcpstatus {

struct Info {
    bool connected = false;      // an MCP server is running
    bool here = false;           // ...working on this project
    bool busy = false;           // ...did something in the last few seconds (on this project)
    int  servers = 0;
    std::string client;          // e.g. "claude-ai"
    std::string project;         // the project name it works on
    std::string lastAction;      // what it did last (on this project)
    long long actionId = 0;      // changes with every new action
};

std::string folder();
long long now();                 // seconds since 1970
// Looks at the heartbeat files. projectFolder = the project open here ("" = none).
Info read(const std::string& projectFolder);

} // namespace mcpstatus
