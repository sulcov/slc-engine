// SLC Engine - connecting Claude: adds the engine's MCP server to the Claude desktop app's settings
#pragma once
#include <string>

namespace claude {

enum class Status {
    NoClaude,       // the Claude desktop app's settings folder doesn't exist
    NotConnected,   // Claude is there, SLC Engine isn't in its MCP servers
    Connected,      // SLC Engine is set up and points at this exe
    OtherExe,       // SLC Engine is set up, but for an exe somewhere else
    BadConfig       // the settings file isn't valid JSON (we don't touch it)
};

std::string desktopConfigPath();   // .../Claude/claude_desktop_config.json (SLC_CLAUDE_CONFIG overrides)
Status desktopStatus(std::string* detail = nullptr);
bool connectDesktop(std::string& message);      // adds / updates "slc-engine" (keeps everything else)
bool disconnectDesktop(std::string& message);
std::string claudeCodeCommand();                // claude mcp add ... for Claude Code
std::string configSnippet();                    // the JSON to paste by hand

} // namespace claude
