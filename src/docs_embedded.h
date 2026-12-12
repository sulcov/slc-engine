// SLC Engine - the documentation pages (docs/*.md), built into the engine for the MCP server
#pragma once
#include <string>
#include <vector>

namespace docs {

struct Page {
    std::string name;   // file name without .md, e.g. "scripting"
    std::string text;   // Markdown
};

const std::vector<Page>& pages();

} // namespace docs
