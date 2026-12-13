#include "updater.h"
#include "platform.h"
#include "version.h"
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

// ---------------------------------------------------------------- small JSON helpers

// reads the JSON string that starts at s[i] == '"'; returns the position after it
static size_t jsonString(const std::string& s, size_t i, std::string& out) {
    out.clear();
    if (i >= s.size() || s[i] != '"') return std::string::npos;
    ++i;
    while (i < s.size() && s[i] != '"') {
        char c = s[i++];
        if (c != '\\') { out += c; continue; }
        if (i >= s.size()) break;
        char e = s[i++];
        switch (e) {
            case 'n': out += '\n'; break;
            case 'r': break;
            case 't': out += "    "; break;
            case 'u': {
                unsigned cp = (unsigned)std::strtoul(s.substr(i, 4).c_str(), nullptr, 16);
                i += 4;
                // keep ASCII; common symbols become simple text (the engine font is ASCII)
                if (cp < 128) out += (char)cp;
                else if (cp == 0x2013 || cp == 0x2014) out += '-';
                else if (cp == 0x2018 || cp == 0x2019) out += '\'';
                else if (cp == 0x201C || cp == 0x201D) out += '"';
                else if (cp == 0x2026) out += "...";
                else if (cp == 0x2192) out += "->";
                else if (cp >= 0xD800 && cp <= 0xDFFF) { if (cp < 0xDC00 && s.compare(i, 2, "\\u") == 0) i += 6; }
                break;
            }
            default: out += e; break;
        }
    }
    return i + 1;
}

// the string value of "key" at or after position `from`
static bool jsonField(const std::string& s, const std::string& key, std::string& out, size_t from = 0, size_t* at = nullptr) {
    std::string k = "\"" + key + "\"";
    size_t p = s.find(k, from);
    while (p != std::string::npos) {
        size_t c = s.find_first_not_of(" \t\r\n", p + k.size());
        if (c != std::string::npos && s[c] == ':') {
            size_t v = s.find_first_not_of(" \t\r\n", c + 1);
            if (v != std::string::npos && s[v] == '"') {
                if (at) *at = v;
                return jsonString(s, v, out) != std::string::npos;
            }
        }
        p = s.find(k, p + 1);
    }
    return false;
}

static long long jsonNumber(const std::string& s, const std::string& key, size_t from) {
    std::string k = "\"" + key + "\":";
    size_t p = s.find(k, from);
    if (p == std::string::npos) return 0;
    return std::strtoll(s.c_str() + p + k.size(), nullptr, 10);
}

// ---------------------------------------------------------------- HTTP (Windows: WinHTTP)

#if defined(_WIN32)
static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

// GET a URL over HTTPS. Redirects (GitHub sends downloads to its CDN) are followed.
static bool httpGet(const std::string& url, std::string& body, std::string& err,
                    const std::function<void(long long, long long)>& progress = nullptr) {
    body.clear();
    std::wstring wurl = wide(url);
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256], path[2048];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { err = "Bad URL"; return false; }

    std::wstring agent = wide(std::string("SLC-Engine/") + SLC_VERSION);
    HINTERNET ses = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = "Can't start the internet connection"; return false; }
    WinHttpSetTimeouts(ses, 10000, 10000, 15000, 30000);
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
    bool ok = false;
    if (req) {
        const wchar_t* hdr = L"Accept: application/vnd.github+json\r\n";
        if (WinHttpSendRequest(req, hdr, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(req, nullptr)) {
            DWORD status = 0, sz = sizeof(status);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
            wchar_t lenBuf[32];
            DWORD lenSz = sizeof(lenBuf);
            long long total = 0;
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lenBuf, &lenSz, WINHTTP_NO_HEADER_INDEX))
                total = _wtoi64(lenBuf);
            if (status == 200) {
                ok = true;
                while (true) {
                    DWORD avail = 0;
                    if (!WinHttpQueryDataAvailable(req, &avail)) { ok = false; err = "The connection was interrupted"; break; }
                    if (avail == 0) break;
                    std::vector<char> buf(avail);
                    DWORD got = 0;
                    if (!WinHttpReadData(req, buf.data(), avail, &got)) { ok = false; err = "The connection was interrupted"; break; }
                    body.append(buf.data(), got);
                    if (progress) progress((long long)body.size(), total);
                }
            } else if (status == 403) {
                err = "GitHub refused the request (too many checks? try again in an hour)";
            } else if (status == 404) {
                err = "No release found on GitHub";
            } else {
                err = "GitHub answered with status " + std::to_string(status);
            }
        } else {
            err = "Can't reach GitHub (are you online?)";
        }
    } else {
        err = "Can't reach GitHub (are you online?)";
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}
#else
static bool httpGet(const std::string&, std::string&, std::string& err,
                    const std::function<void(long long, long long)>& = nullptr) {
    err = "Automatic updates are available in the Windows version";
    return false;
}
#endif

// ---------------------------------------------------------------- updater

Updater::~Updater() { join(); }

void Updater::join() {
    if (worker.joinable()) worker.join();
}

void Updater::setError(const std::string& e) {
    std::lock_guard<std::mutex> g(m);
    err = e;
}

std::string Updater::latestVersion() const { std::lock_guard<std::mutex> g(m); return latest; }
std::string Updater::releaseNotes() const { std::lock_guard<std::mutex> g(m); return notes; }
std::string Updater::releaseUrl() const { std::lock_guard<std::mutex> g(m); return pageUrl; }
std::string Updater::error() const { std::lock_guard<std::mutex> g(m); return err; }
bool Updater::notesLoaded() const { std::lock_guard<std::mutex> g(m); return haveNotes; }

int Updater::compareVersions(const std::string& a, const std::string& b) {
    auto parts = [](std::string v) {
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
        int x[3] = {0, 0, 0};
        std::sscanf(v.c_str(), "%d.%d.%d", &x[0], &x[1], &x[2]);
        return std::vector<int>{x[0], x[1], x[2]};
    };
    std::vector<int> pa = parts(a), pb = parts(b);
    for (int i = 0; i < 3; ++i)
        if (pa[i] != pb[i]) return pa[i] < pb[i] ? -1 : 1;
    return 0;
}

void Updater::parseRelease(const std::string& body, std::string& tag, std::string& text, std::string& html,
                           std::string& dl, long long& size) {
    jsonField(body, "tag_name", tag);
    jsonField(body, "body", text);
    jsonField(body, "html_url", html);
    // the asset named SLCEngine.exe
    size = 0;
    size_t at = 0, from = 0;
    std::string name;
    while (jsonField(body, "name", name, from, &at)) {
        if (name == "SLCEngine.exe") {
            jsonField(body, "browser_download_url", dl, at);
            size = jsonNumber(body, "size", at);
            break;
        }
        from = at + 1;
    }
}

void Updater::check() {
    State s = st.load();
    if (s == State::Checking || s == State::Downloading) return;
    join();
    st = State::Checking;
    worker = std::thread([this]() {
        std::string body, e;
        std::string api = std::string("https://api.github.com/repos/") + REPO + "/releases/latest";
        if (!httpGet(api, body, e)) { setError(e); st = State::Failed; return; }
        std::string tag, text, html, dl;
        long long size = 0;
        parseRelease(body, tag, text, html, dl, size);
        {
            std::lock_guard<std::mutex> g(m);
            latest = tag.empty() ? "" : (tag[0] == 'v' ? tag.substr(1) : tag);
            notes = text;
            pageUrl = html;
            url = dl;
            assetSize = size;
            haveNotes = true;
        }
        if (tag.empty()) { setError("GitHub's answer had no version"); st = State::Failed; return; }
        bool newer = compareVersions(tag, SLC_VERSION) > 0;
        if (newer && dl.empty()) { setError("The new release has no SLCEngine.exe yet - try again in a minute"); st = State::Failed; return; }
        st = newer ? State::Available : State::UpToDate;
    });
}

void Updater::download() {
    if (st.load() != State::Available) return;
    join();
    st = State::Downloading;
    prog = 0;
    worker = std::thread([this]() {
        std::string u;
        long long expect;
        {
            std::lock_guard<std::mutex> g(m);
            u = url;
            expect = assetSize;
        }
        std::string body, e;
        bool ok = httpGet(u, body, e, [this, expect](long long got, long long total) {
            long long t = total > 0 ? total : expect;
            if (t > 0) prog = (float)((double)got / (double)t);
        });
        if (!ok) { setError(e); st = State::Failed; return; }
        if (body.size() < 2 || body[0] != 'M' || body[1] != 'Z' || (expect > 0 && (long long)body.size() != expect)) {
            setError("The download is damaged - please try again");
            st = State::Failed;
            return;
        }
        std::string dst = plat::exeDir() + "SLCEngine.new.exe";
        FILE* f = nullptr;
#if defined(_WIN32)
        _wfopen_s(&f, wide(dst).c_str(), L"wb");  // the path can have any characters
#else
        f = std::fopen(dst.c_str(), "wb");
#endif
        if (!f) { setError("Can't write next to the engine (is the folder read-only?)"); st = State::Failed; return; }
        std::fwrite(body.data(), 1, body.size(), f);
        std::fclose(f);
        prog = 1;
        st = State::Downloaded;
    });
}

bool Updater::install(std::string& error) {
#if defined(_WIN32)
    if (st.load() != State::Downloaded) { error = "Nothing downloaded yet"; return false; }
    std::wstring exe = wide(plat::exePath());
    std::wstring dir = exe.substr(0, exe.find_last_of(L"\\/") + 1);
    std::wstring old = dir + L"SLCEngine.old.exe", fresh = dir + L"SLCEngine.new.exe";
    std::wstring target = exe;  // keep the name the user gave the exe
    // a running exe can't be overwritten, but it can be renamed. An older copy may still be
    // running (for example the engine that Claude started for MCP), so it can't be deleted:
    // then the running engine moves aside under a new name instead.
    DeleteFileW(old.c_str());
    bool moved = MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    for (int i = 2; !moved && i < 100; i++) {
        old = dir + L"SLCEngine.old" + std::to_wstring(i) + L".exe";
        DeleteFileW(old.c_str());
        moved = MoveFileExW(exe.c_str(), old.c_str(), 0) != 0;
    }
    if (!moved) { error = "Can't rename the running engine"; return false; }
    if (!MoveFileExW(fresh.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);  // put it back
        error = "Can't put the new engine in place";
        return false;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, target.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string t(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, target.c_str(), -1, &t[0], n, nullptr, nullptr);
    if (!plat::restartWith(t)) { error = "Updated - please start SLC Engine again"; return false; }
    return true;
#else
    error = "Automatic updates are available in the Windows version";
    return false;
#endif
}

void Updater::cleanup() {
#if defined(_WIN32)
    // delete every old copy that is no longer running
    std::wstring dir = wide(plat::exeDir());
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L"\\";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"SLCEngine.old*.exe").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do DeleteFileW((dir + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
#endif
}

void Updater::fake(const std::string& version, const std::string& n) {
    join();
    std::lock_guard<std::mutex> g(m);
    latest = version;
    notes = n;
    haveNotes = true;
    st = compareVersions(version, SLC_VERSION) > 0 ? State::Available : State::UpToDate;
}
