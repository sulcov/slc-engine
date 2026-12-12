#include "datasave.h"
#include "platform.h"
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

std::string DataSave::fileFor(const std::string& gameName) {
    std::string safe;
    for (char c : gameName) safe += std::string("\\/:*?\"<>|").find(c) == std::string::npos ? c : '_';
    if (safe.empty()) safe = "game";
    fs::path dir = fs::u8path(plat::userDataDir()) / "saves";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return (dir / fs::u8path(safe + ".json")).u8string();
}

void DataSave::open(const std::string& gameName, bool keep) {
    flush();
    data = json::Value::object();
    persist = keep;
    dirty = false;
    opened = true;
    file = keep ? fileFor(gameName) : "";
    if (!keep) return;
    std::ifstream f(fs::u8path(file), std::ios::binary);
    if (!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    json::Value v;
    if (json::tryParse(ss.str(), v) && v.isObject()) data = v;
}

bool DataSave::has(const std::string& key) const { return data.find(key) != nullptr; }
const json::Value* DataSave::get(const std::string& key) const { return data.find(key); }

void DataSave::set(const std::string& key, const json::Value& v) {
    data[key] = v;
    dirty = true;
}

void DataSave::remove(const std::string& key) {
    data.remove(key);
    dirty = true;
}

void DataSave::clear() {
    data = json::Value::object();
    dirty = true;
}

void DataSave::flush() {
    if (!dirty || !persist || file.empty()) { dirty = false; return; }
    // write to a new file first, then replace: a crash can't leave half a save behind
    std::string tmp = file + ".tmp";
    {
        std::ofstream f(fs::u8path(tmp), std::ios::binary);
        f << json::dump(data, 2) << "\n";
        if (!f) return;
    }
    std::error_code ec;
    fs::rename(fs::u8path(tmp), fs::u8path(file), ec);
    if (ec) {
        fs::remove(fs::u8path(file), ec);
        fs::rename(fs::u8path(tmp), fs::u8path(file), ec);
    }
    dirty = false;
}
