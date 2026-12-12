// SLC Engine - checks GitHub Releases for a newer engine and installs it
//
// 1. check():    asks https://api.github.com/repos/<repo>/releases/latest (in the background)
// 2. download(): saves the new SLCEngine.exe next to the running one as SLCEngine.new.exe
// 3. install():  renames the running exe to SLCEngine.old.exe, puts the new one in its place
//                and starts it. The old file is deleted on the next start (cleanup()).
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

class Updater {
public:
    enum class State { Idle, Checking, UpToDate, Available, Downloading, Downloaded, Failed };

    static constexpr const char* REPO = "sulcov/slc-engine";

    ~Updater();
    void check();                 // background
    void download();              // background, after check() found an update
    bool install(std::string& error);  // swaps the exe and starts the new one; the caller then quits
    static void cleanup();        // removes SLCEngine.old.exe from an earlier update

    State state() const { return st.load(); }
    float progress() const { return prog.load(); }   // 0..1 while downloading
    std::string latestVersion() const;
    std::string releaseNotes() const;
    std::string releaseUrl() const;
    std::string error() const;
    bool notesLoaded() const;

    // for the automatic test: pretend GitHub answered
    void fake(const std::string& version, const std::string& notes);

    static int compareVersions(const std::string& a, const std::string& b);  // <0, 0, >0
    // reads GitHub's "latest release" JSON
    static void parseRelease(const std::string& json, std::string& tag, std::string& notes, std::string& pageUrl,
                             std::string& exeUrl, long long& exeSize);

private:
    std::atomic<State> st{State::Idle};
    std::atomic<float> prog{0};
    mutable std::mutex m;
    std::string latest, notes, url, pageUrl, err;
    long long assetSize = 0;
    bool haveNotes = false;
    std::thread worker;

    void join();
    void setError(const std::string& e);
};
