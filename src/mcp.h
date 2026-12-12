// SLC Engine - MCP server: lets Claude (or any MCP client) build in the engine
//
//   SLCEngine.exe --mcp
//
// Speaks the Model Context Protocol (JSON-RPC 2.0, one message per line) on stdin/stdout.
// It works on the same project folders as the editor: every change is saved right away,
// and an open editor picks it up automatically. Nothing is shown on screen.
#pragma once
#include "editor.h"
#include "project.h"

int runMcpServer(Editor& editor, project::Library& library);
