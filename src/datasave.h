// SLC Engine - DataSave: what a game remembers between plays (scores, unlocked levels, settings)
//
// One small JSON file per game in the user's settings folder:
//   Windows: %APPDATA%\SLC Engine\saves\<game>.json     Linux: ~/.config/slc-engine/saves/<game>.json
#pragma once
#include "json.h"
#include <string>

class DataSave {
public:
    // Loads the save of a game. persist = false keeps everything in memory only (test runs).
    void open(const std::string& gameName, bool persist = true);
    bool isOpen() const { return opened; }
    const std::string& path() const { return file; }

    bool has(const std::string& key) const;
    const json::Value* get(const std::string& key) const;
    void set(const std::string& key, const json::Value& v);
    void remove(const std::string& key);
    void clear();
    const json::Value& all() const { return data; }
    size_t size() const { return data.size(); }

    void flush();                 // writes the file if something changed
    static std::string fileFor(const std::string& gameName);

private:
    json::Value data = json::Value::object();
    std::string file;
    bool opened = false, persist = true, dirty = false;
};
