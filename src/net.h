// SLC Engine - multiplayer hosted by a player (UDP)
//
// One player HOSTS a game from the editor's TEST menu. Others JOIN with the game's code
// (the host's address and port, written as 10 letters and digits) or pick it from the list of
// games on the same network. When someone joins, the host sends them its scene, so they play
// the same world. Every player sends where they are 20 times a second; scripts can send their
// own messages to everyone (these are sent again until they arrive).
//
// Over the internet the host's router has to forward the game's UDP port (see docs/multiplayer.md).
#pragma once
#include "kmath.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace net {

constexpr int DEFAULT_PORT = 47801;   // the first free port from here is used
constexpr int PORT_RANGE = 10;
constexpr int MAX_PLAYERS = 16;

struct PlayerInfo {
    int id = 0;
    std::string name;
    vec3 pos;
    float yaw = 0, pitch = 0;
    bool crouch = false;
};

struct GameInfo {          // a game on the network (from the browser)
    std::string address;   // "192.168.1.20"
    int port = 0;
    std::string game, host;
    int players = 0;
    std::string code;
    int missed = 0;        // refreshes without an answer
};

struct Message {
    int from = 0;
    std::string name, value;   // value: JSON text (scripts send numbers, text, lists...)
};

enum class State { Off, Hosting, Connecting, Downloading, Joined, Failed };

// "AB3D-7KQ9X" <-> address + port
std::string encodeCode(uint32_t ip, uint16_t port);
bool decodeCode(const std::string& code, uint32_t& ip, uint16_t& port);
// a code, "1.2.3.4" or "1.2.3.4:47801"
bool parseTarget(const std::string& text, uint32_t& ip, uint16_t& port);
std::string ipText(uint32_t ip);
uint32_t localAddress();   // this computer's address on the network (127.0.0.1 if none)

class Socket;

class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool host(const std::string& playerName, const std::string& gameName, const std::string& sceneText, int port = 0);
    bool join(const std::string& codeOrAddress, const std::string& playerName);
    void leave();
    void update(float dt);   // call every frame: sends and receives

    void setMine(const vec3& pos, float yaw, float pitch, bool crouch);
    void send(const std::string& name, const std::string& valueJson);   // to everyone else

    State state() const { return st; }
    bool active() const { return st == State::Hosting || st == State::Joined; }
    bool isHost() const { return st == State::Hosting; }
    const std::string& error() const { return err; }
    const std::string& code() const { return gameCode; }
    const std::string& gameName() const { return game; }
    int  myId() const { return me.id; }
    const std::string& myName() const { return me.name; }
    int  port() const { return boundPort; }
    float progress() const;                    // downloading the scene: 0..1
    const std::string& scene() const { return sceneText; }   // joined: the host's scene
    const std::vector<PlayerInfo>& others() const { return otherList; }   // everyone but me
    std::string nameOf(int id) const;

    // events since the last call (the caller empties them)
    std::vector<Message> inbox;
    std::vector<int> joinedIds, leftIds;
    std::map<int, std::string> leftNames;      // names of players that left (kept for the events)

private:
    struct Peer {                               // host: a joined player
        uint32_t ip = 0;
        uint16_t port = 0;
        PlayerInfo info;
        float silent = 0;
        uint32_t nextSeq = 1;                   // reliable messages to them
        std::map<uint32_t, std::pair<std::string, float>> unacked;   // seq -> packet, time since sent
        std::set<uint32_t> got;                 // seqs received from them
    };
    void handle(const std::string& pkt, uint32_t ip, uint16_t port);
    void sendTo(uint32_t ip, uint16_t port, const std::string& pkt);
    void reliable(Peer& p, const std::string& pkt);   // pkt without seq; seq is added
    void deliver(const Message& m);
    Peer* peerAt(uint32_t ip, uint16_t port);
    void dropPeer(int id);

    Socket* sock = nullptr;
    State st = State::Off;
    std::string err, game, gameCode, sceneText;
    PlayerInfo me;
    int boundPort = 0;
    // host
    std::vector<Peer> peers;
    int nextId = 2;
    // client
    uint32_t hostIp = 0;
    uint16_t hostPort = 0;
    Peer hostPeer;                              // reliable channel to the host
    float helloTimer = 0, silent = 0, sendTimer = 0;
    size_t sceneSize = 0;
    int chunks = 0;
    std::vector<std::string> chunkData;
    std::vector<float> chunkAsked;
    std::vector<PlayerInfo> otherList;
    std::map<int, PlayerInfo> target;           // latest positions (others are moved smoothly towards them)
    bool gotPlayers = false;                    // the players already there when we joined are not "joined" events
};

// finds games on the same network
class Browser {
public:
    Browser();
    ~Browser();
    void refresh();            // asks again
    void update(float dt);
    std::vector<GameInfo> games;
    bool searching() const { return age < 1.5f; }
private:
    Socket* sock = nullptr;
    float age = 99, again = 0;
};

} // namespace net
