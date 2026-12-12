#include "net.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace net {

static const char MAGIC[4] = {'S', 'L', 'N', '1'};
static const size_t CHUNK = 1000;
static const float TIMEOUT = 6.0f;

// ---------------------------------------------------------------- sockets

class Socket {
public:
    ~Socket() { close(); }
    bool open(int port, bool broadcast) {
#ifdef _WIN32
        static bool started = false;
        if (!started) { WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return false; started = true; }
#endif
        fd = (long long)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (!valid()) return false;
        if (broadcast) { int on = 1; setsockopt(sfd(), SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof(on)); }
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        a.sin_port = htons((uint16_t)port);
        if (bind(sfd(), (sockaddr*)&a, sizeof(a)) != 0) { close(); return false; }
#ifdef _WIN32
        u_long nb = 1;
        ioctlsocket(sfd(), FIONBIO, &nb);
#else
        fcntl((int)fd, F_SETFL, fcntl((int)fd, F_GETFL, 0) | O_NONBLOCK);
#endif
        sockaddr_in b{};
        socklen_t bl = sizeof(b);
        getsockname(sfd(), (sockaddr*)&b, &bl);
        localPort = ntohs(b.sin_port);
        return true;
    }
    void close() {
        if (!valid()) return;
#ifdef _WIN32
        closesocket(sfd());
#else
        ::close((int)fd);
#endif
        fd = -1;
    }
    bool valid() const {
#ifdef _WIN32
        return fd != (long long)INVALID_SOCKET && fd != -1;
#else
        return fd >= 0;
#endif
    }
    void sendTo(uint32_t ip, uint16_t port, const std::string& data) {
        if (!valid()) return;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(ip);
        a.sin_port = htons(port);
        sendto(sfd(), data.data(), (int)data.size(), 0, (sockaddr*)&a, sizeof(a));
    }
    bool recv(std::string& out, uint32_t& ip, uint16_t& port) {
        if (!valid()) return false;
        char buf[2048];
        sockaddr_in a{};
        socklen_t al = sizeof(a);
        int n = (int)recvfrom(sfd(), buf, sizeof(buf), 0, (sockaddr*)&a, &al);
        if (n <= 0) return false;
        out.assign(buf, (size_t)n);
        ip = ntohl(a.sin_addr.s_addr);
        port = ntohs(a.sin_port);
        return true;
    }
    int localPort = 0;
private:
#ifdef _WIN32
    SOCKET sfd() const { return (SOCKET)fd; }
#else
    int sfd() const { return (int)fd; }
#endif
    long long fd = -1;
};

// ---------------------------------------------------------------- packets

struct Writer {
    std::string b;
    explicit Writer(char type) { b.assign(MAGIC, 4); b.push_back(type); }
    void u8(unsigned v) { b.push_back((char)(v & 255)); }
    void u16(unsigned v) { u8(v); u8(v >> 8); }
    void u32(uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); }
    void f32(float f) { uint32_t v; std::memcpy(&v, &f, 4); u32(v); }
    void vec(const vec3& v) { f32(v.x); f32(v.y); f32(v.z); }
    void str(const std::string& s) { u32((uint32_t)s.size()); b += s; }
};

struct Reader {
    const std::string& b;
    size_t p = 5;
    bool bad = false;
    explicit Reader(const std::string& s) : b(s) {}
    unsigned u8() { if (p >= b.size()) { bad = true; return 0; } return (unsigned char)b[p++]; }
    unsigned u16() { unsigned a = u8(); return a | (u8() << 8); }
    uint32_t u32() { uint32_t a = u16(); return a | ((uint32_t)u16() << 16); }
    float f32() { uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return std::isfinite(f) ? f : 0.0f; }
    vec3 vec() { vec3 v; v.x = f32(); v.y = f32(); v.z = f32(); return v; }
    std::string str() {
        uint32_t n = u32();
        if (bad || n > b.size() - std::min(p, b.size())) { bad = true; return ""; }
        std::string s = b.substr(p, n);
        p += n;
        return s;
    }
};

static bool isPacket(const std::string& s) { return s.size() >= 5 && std::memcmp(s.data(), MAGIC, 4) == 0; }

// ---------------------------------------------------------------- codes and addresses

static const char* ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // no I, L, O, U

std::string encodeCode(uint32_t ip, uint16_t port) {
    uint64_t v = ((uint64_t)ip << 16) | port;   // 48 bits -> 10 characters
    std::string s;
    for (int i = 0; i < 10; ++i) { s.insert(s.begin(), ALPHABET[v & 31]); v >>= 5; }
    return s.substr(0, 5) + "-" + s.substr(5);
}

bool decodeCode(const std::string& code, uint32_t& ip, uint16_t& port) {
    uint64_t v = 0;
    int n = 0;
    for (char c : code) {
        if (c == '-' || c == ' ') continue;
        char u = (char)std::toupper((unsigned char)c);
        if (u == 'O') u = '0';
        if (u == 'I' || u == 'L') u = '1';
        const char* f = std::strchr(ALPHABET, u);
        if (!f || !u) return false;
        v = (v << 5) | (uint64_t)(f - ALPHABET);
        ++n;
    }
    if (n != 10) return false;
    ip = (uint32_t)(v >> 16);
    port = (uint16_t)(v & 0xFFFF);
    return ip != 0 && port != 0;
}

bool parseTarget(const std::string& text, uint32_t& ip, uint16_t& port) {
    std::string t;
    for (char c : text) if (c != ' ') t += c;
    unsigned a, b, c, d, pt = DEFAULT_PORT;
    char extra;
    if (std::sscanf(t.c_str(), "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &pt, &extra) == 5 ||
        (std::sscanf(t.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 && (pt = DEFAULT_PORT))) {
        if (a > 255 || b > 255 || c > 255 || d > 255 || pt == 0 || pt > 65535) return false;
        ip = (a << 24) | (b << 16) | (c << 8) | d;
        port = (uint16_t)pt;
        return true;
    }
    if (t == "localhost") { ip = 0x7F000001; port = DEFAULT_PORT; return true; }
    return decodeCode(t, ip, port);
}

std::string ipText(uint32_t ip) {
    char b[24];
    std::snprintf(b, sizeof(b), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return b;
}

uint32_t localAddress() {
    // "connect" a UDP socket towards the internet (nothing is sent) and see which address it got
#ifdef _WIN32
    static bool started = false;
    if (!started) { WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return 0x7F000001; started = true; }
    SOCKET fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd == INVALID_SOCKET) return 0x7F000001;
#else
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return 0x7F000001;
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x08080808);
    a.sin_port = htons(53);
    uint32_t ip = 0x7F000001;
    if (connect(fd, (sockaddr*)&a, sizeof(a)) == 0) {
        sockaddr_in b{};
        socklen_t bl = sizeof(b);
        if (getsockname(fd, (sockaddr*)&b, &bl) == 0 && b.sin_addr.s_addr) ip = ntohl(b.sin_addr.s_addr);
    }
#ifdef _WIN32
    closesocket(fd);
#else
    ::close(fd);
#endif
    return ip;
}

// ---------------------------------------------------------------- session

Session::Session() {}
Session::~Session() { leave(); }

bool Session::host(const std::string& playerName, const std::string& gameName, const std::string& text, int port) {
    leave();
    sock = new Socket();
    bool ok = false;
    if (port > 0) ok = sock->open(port, true);
    else
        for (int p = DEFAULT_PORT; p < DEFAULT_PORT + PORT_RANGE && !ok; ++p) ok = sock->open(p, true);
    if (!ok) { delete sock; sock = nullptr; st = State::Failed; err = "No free network port (47801-47810)"; return false; }
    boundPort = sock->localPort;
    st = State::Hosting;
    me = PlayerInfo();
    me.id = 1;
    me.name = playerName.empty() ? "Host" : playerName;
    game = gameName;
    sceneText = text;
    gameCode = encodeCode(localAddress(), (uint16_t)boundPort);
    peers.clear();
    nextId = 2;
    return true;
}

bool Session::join(const std::string& target, const std::string& playerName) {
    leave();
    uint32_t ip;
    uint16_t port;
    if (!parseTarget(target, ip, port)) { st = State::Failed; err = "That isn't a game code or an address"; return false; }
    sock = new Socket();
    if (!sock->open(0, false)) { delete sock; sock = nullptr; st = State::Failed; err = "Can't open a network port"; return false; }
    boundPort = sock->localPort;
    hostIp = ip;
    hostPort = port;
    hostPeer = Peer();
    hostPeer.ip = ip;
    hostPeer.port = port;
    me = PlayerInfo();
    me.name = playerName.empty() ? "Player" : playerName;
    gameCode = encodeCode(ip, port);
    st = State::Connecting;
    gotPlayers = false;
    helloTimer = 0;
    silent = 0;
    chunks = 0;
    chunkData.clear();
    chunkAsked.clear();
    return true;
}

void Session::leave() {
    if (sock) {
        Writer w('B');
        if (st == State::Hosting) for (const Peer& p : peers) sock->sendTo(p.ip, p.port, w.b);
        else if (st != State::Off) sock->sendTo(hostIp, hostPort, w.b);
        delete sock;
        sock = nullptr;
    }
    if (st != State::Failed) st = State::Off;
    peers.clear();
    otherList.clear();
    target.clear();
    inbox.clear();
    joinedIds.clear();
    leftIds.clear();
    sceneText.clear();
}

float Session::progress() const {
    if (st == State::Joined || st == State::Hosting) return 1;
    if (chunks <= 0) return 0;
    int have = 0;
    for (const std::string& c : chunkData) if (!c.empty()) ++have;
    return (float)have / (float)chunks;
}

std::string Session::nameOf(int id) const {
    if (id == me.id) return me.name;
    for (const PlayerInfo& p : otherList) if (p.id == id) return p.name;
    auto it = leftNames.find(id);
    return it != leftNames.end() ? it->second : "?";
}

void Session::setMine(const vec3& pos, float yaw, float pitch, bool crouch) {
    me.pos = pos;
    me.yaw = yaw;
    me.pitch = pitch;
    me.crouch = crouch;
}

void Session::sendTo(uint32_t ip, uint16_t port, const std::string& pkt) { if (sock) sock->sendTo(ip, port, pkt); }

void Session::reliable(Peer& p, const std::string& body) {
    // body: a full 'M' packet whose first 4 payload bytes are the seq, filled in here
    std::string pkt = body;
    uint32_t seq = p.nextSeq++;
    for (int i = 0; i < 4; ++i) pkt[5 + (size_t)i] = (char)((seq >> (8 * i)) & 255);
    p.unacked[seq] = {pkt, 0.0f};
    sendTo(p.ip, p.port, pkt);
}

static std::string messagePacket(int from, const std::string& name, const std::string& value) {
    Writer w('M');
    w.u32(0);   // seq
    w.u32((uint32_t)from);
    w.str(name);
    w.str(value);
    return w.b;
}

void Session::deliver(const Message& m) {
    inbox.push_back(m);
    if (inbox.size() > 1000) inbox.erase(inbox.begin());   // nobody reads them
}

void Session::send(const std::string& name, const std::string& value) {
    if (st == State::Hosting) {
        std::string pkt = messagePacket(me.id, name, value);
        for (Peer& p : peers) reliable(p, pkt);
    } else if (st == State::Joined) {
        reliable(hostPeer, messagePacket(me.id, name, value));
    }
}

Session::Peer* Session::peerAt(uint32_t ip, uint16_t port) {
    for (Peer& p : peers) if (p.ip == ip && p.port == port) return &p;
    return nullptr;
}

void Session::dropPeer(int id) {
    for (size_t i = 0; i < peers.size(); ++i)
        if (peers[i].info.id == id) {
            leftNames[id] = peers[i].info.name;
            leftIds.push_back(id);
            peers.erase(peers.begin() + (long)i);
            return;
        }
}

void Session::handle(const std::string& pkt, uint32_t ip, uint16_t port) {
    if (!isPacket(pkt)) return;
    char type = pkt[4];
    Reader r(pkt);
    if (st == State::Hosting) {
        if (type == 'W') {   // the game browser asks who is there
            Writer w('I');
            w.str(game);
            w.str(me.name);
            w.u8((unsigned)peers.size() + 1);
            w.u16((unsigned)boundPort);
            sendTo(ip, port, w.b);
            return;
        }
        Peer* p = peerAt(ip, port);
        if (type == 'H') {
            std::string version = r.str(), name = r.str();
            if (r.bad) return;
            if (version != "1") { Writer w('R'); w.str("This game is made with another version of SLC Engine"); sendTo(ip, port, w.b); return; }
            if (!p) {
                if ((int)peers.size() + 1 >= MAX_PLAYERS) { Writer w('R'); w.str("The game is full"); sendTo(ip, port, w.b); return; }
                Peer np;
                np.ip = ip;
                np.port = port;
                np.info.id = nextId++;
                np.info.name = name.empty() ? "Player" : name.substr(0, 24);
                // the same name twice: add the number
                for (const Peer& o : peers) if (o.info.name == np.info.name || me.name == np.info.name) np.info.name += " " + std::to_string(np.info.id);
                peers.push_back(np);
                p = &peers.back();
                joinedIds.push_back(p->info.id);
            }
            Writer w('J');
            w.u32((uint32_t)p->info.id);
            w.u32((uint32_t)sceneText.size());
            w.u32((uint32_t)((sceneText.size() + CHUNK - 1) / CHUNK));
            w.str(game);
            w.str(p->info.name);
            sendTo(ip, port, w.b);
            return;
        }
        if (!p) return;
        p->silent = 0;
        if (type == 'C') {
            uint32_t i = r.u32();
            if (r.bad || (size_t)i * CHUNK >= sceneText.size()) return;
            Writer w('D');
            w.u32(i);
            w.str(sceneText.substr((size_t)i * CHUNK, CHUNK));
            sendTo(ip, port, w.b);
        } else if (type == 'S') {
            vec3 pos = r.vec();
            float yaw = r.f32(), pitch = r.f32();
            bool cr = r.u8() != 0;
            if (r.bad) return;
            p->info.pos = pos; p->info.yaw = yaw; p->info.pitch = pitch; p->info.crouch = cr;
        } else if (type == 'M') {
            uint32_t seq = r.u32(), from = r.u32();
            std::string name = r.str(), value = r.str();
            (void)from;
            if (r.bad) return;
            Writer a('A');
            a.u32(seq);
            sendTo(ip, port, a.b);
            if (p->got.count(seq)) return;
            p->got.insert(seq);
            Message m{p->info.id, name, value};
            deliver(m);
            std::string fwd = messagePacket(p->info.id, name, value);
            for (Peer& o : peers) if (&o != p) reliable(o, fwd);
        } else if (type == 'A') {
            p->unacked.erase(r.u32());
        } else if (type == 'B') {
            dropPeer(p->info.id);
        }
        return;
    }
    // a player in someone else's game
    if (ip != hostIp || port != hostPort) return;
    silent = 0;
    if (type == 'R') { err = r.str(); st = State::Failed; return; }
    if (type == 'J' && st == State::Connecting) {
        me.id = (int)r.u32();
        sceneSize = r.u32();
        chunks = (int)r.u32();
        game = r.str();
        std::string given = r.str();
        if (r.bad || chunks > 100000) { st = State::Failed; err = "The host sent something this version can't read"; return; }
        if (!given.empty()) me.name = given;
        chunkData.assign((size_t)chunks, "");
        chunkAsked.assign((size_t)chunks, 99.0f);
        st = chunks ? State::Downloading : State::Joined;
        return;
    }
    if (type == 'D' && st == State::Downloading) {
        uint32_t i = r.u32();
        std::string d = r.str();
        if (r.bad || i >= (uint32_t)chunks) return;
        chunkData[i] = d.empty() ? std::string(1, '\0') : d;
        bool all = true;
        for (const std::string& c : chunkData) if (c.empty()) all = false;
        if (all) {
            sceneText.clear();
            for (const std::string& c : chunkData) sceneText += c;
            sceneText.resize(std::min(sceneText.size(), sceneSize));
            st = State::Joined;
        }
        return;
    }
    if (st != State::Joined) return;
    if (type == 'P') {
        unsigned n = r.u8();
        std::map<int, PlayerInfo> now;
        for (unsigned i = 0; i < n && !r.bad; ++i) {
            PlayerInfo pi;
            pi.id = (int)r.u32();
            pi.name = r.str();
            pi.pos = r.vec();
            pi.yaw = r.f32();
            pi.pitch = r.f32();
            pi.crouch = r.u8() != 0;
            if (!r.bad && pi.id != me.id) now[pi.id] = pi;
        }
        if (r.bad) return;
        for (auto& [id, pi] : now) {
            bool known = target.count(id) != 0;
            target[id] = pi;
            if (!known) {
                otherList.push_back(pi);
                if (gotPlayers) joinedIds.push_back(id);
            }
        }
        gotPlayers = true;
        for (size_t i = 0; i < otherList.size();) {
            if (!now.count(otherList[i].id)) {
                leftNames[otherList[i].id] = otherList[i].name;
                leftIds.push_back(otherList[i].id);
                target.erase(otherList[i].id);
                otherList.erase(otherList.begin() + (long)i);
            } else ++i;
        }
    } else if (type == 'M') {
        uint32_t seq = r.u32(), from = r.u32();
        std::string name = r.str(), value = r.str();
        if (r.bad) return;
        Writer a('A');
        a.u32(seq);
        sendTo(ip, port, a.b);
        if (hostPeer.got.count(seq)) return;
        hostPeer.got.insert(seq);
        deliver(Message{(int)from, name, value});
    } else if (type == 'A') {
        hostPeer.unacked.erase(r.u32());
    } else if (type == 'B') {
        st = State::Failed;
        err = "The host ended the game";
    }
}

void Session::update(float dt) {
    if (!sock) return;
    std::string pkt;
    uint32_t ip;
    uint16_t port;
    for (int guard = 0; guard < 2000 && sock && sock->recv(pkt, ip, port); ++guard) handle(pkt, ip, port);
    if (!sock) return;
    sendTimer += dt;
    bool tick = sendTimer >= 0.05f;   // 20 times a second
    if (tick) sendTimer = 0;
    auto resend = [&](Peer& p) {
        for (auto& [seq, e] : p.unacked) {
            e.second += dt;
            if (e.second > 0.25f) { e.second = 0; sendTo(p.ip, p.port, e.first); }
        }
    };
    if (st == State::Hosting) {
        for (Peer& p : peers) { p.silent += dt; resend(p); }
        std::vector<int> gone;
        for (const Peer& p : peers) if (p.silent > TIMEOUT) gone.push_back(p.info.id);
        for (int id : gone) dropPeer(id);
        if (tick && !peers.empty()) {
            Writer w('P');
            w.u8((unsigned)peers.size() + 1);
            auto put = [&](const PlayerInfo& pi) {
                w.u32((uint32_t)pi.id); w.str(pi.name); w.vec(pi.pos); w.f32(pi.yaw); w.f32(pi.pitch); w.u8(pi.crouch ? 1 : 0);
            };
            put(me);
            for (const Peer& p : peers) put(p.info);
            for (const Peer& p : peers) sendTo(p.ip, p.port, w.b);
        }
        otherList.clear();
        for (const Peer& p : peers) otherList.push_back(p.info);
        return;
    }
    silent += dt;
    if (silent > TIMEOUT && st != State::Failed) {
        err = st == State::Connecting ? "No game answered at that code" : "Lost the connection to the host";
        st = State::Failed;
        return;
    }
    if (st == State::Connecting) {
        helloTimer -= dt;
        if (helloTimer <= 0) {
            helloTimer = 0.4f;
            Writer w('H');
            w.str("1");
            w.str(me.name);
            sendTo(hostIp, hostPort, w.b);
        }
    } else if (st == State::Downloading) {
        int asked = 0;
        for (int i = 0; i < chunks && asked < 16; ++i) {
            if (!chunkData[(size_t)i].empty()) continue;
            chunkAsked[(size_t)i] += dt;
            if (chunkAsked[(size_t)i] > 0.3f) {
                chunkAsked[(size_t)i] = 0;
                Writer w('C');
                w.u32((uint32_t)i);
                sendTo(hostIp, hostPort, w.b);
            }
            ++asked;
        }
    } else if (st == State::Joined) {
        resend(hostPeer);
        if (tick) {
            Writer w('S');
            w.vec(me.pos);
            w.f32(me.yaw);
            w.f32(me.pitch);
            w.u8(me.crouch ? 1 : 0);
            sendTo(hostIp, hostPort, w.b);
        }
        // others glide towards their latest position (updates come 20 times a second)
        float k = 1.0f - std::exp(-dt * 15.0f);
        for (PlayerInfo& p : otherList) {
            auto it = target.find(p.id);
            if (it == target.end()) continue;
            const PlayerInfo& t = it->second;
            if (length(t.pos - p.pos) > 8) p.pos = t.pos;   // teleported
            else p.pos = p.pos + (t.pos - p.pos) * k;
            float dy = std::remainder(t.yaw - p.yaw, 6.2831853f);
            p.yaw += dy * k;
            p.pitch += (t.pitch - p.pitch) * k;
            p.crouch = t.crouch;
            p.name = t.name;
        }
    }
}

// ---------------------------------------------------------------- browser

Browser::Browser() {}
Browser::~Browser() { delete sock; }

void Browser::refresh() {
    if (!sock) {
        sock = new Socket();
        if (!sock->open(0, true)) { delete sock; sock = nullptr; return; }
    }
    for (GameInfo& g : games) g.missed++;
    games.erase(std::remove_if(games.begin(), games.end(), [](const GameInfo& g) { return g.missed > 2; }), games.end());
    age = 0;
    again = 0;
    Writer w('W');
    for (int p = DEFAULT_PORT; p < DEFAULT_PORT + PORT_RANGE; ++p) {
        sock->sendTo(0xFFFFFFFF, (uint16_t)p, w.b);   // everyone on the network
        sock->sendTo(0x7F000001, (uint16_t)p, w.b);   // and this computer
    }
}

void Browser::update(float dt) {
    if (!sock) return;
    age += dt;
    again += dt;
    if (again > 3) refresh();   // the list stays fresh while it is shown
    std::string pkt;
    uint32_t ip;
    uint16_t port;
    while (sock->recv(pkt, ip, port)) {
        if (!isPacket(pkt) || pkt[4] != 'I') continue;
        Reader r(pkt);
        GameInfo g;
        g.game = r.str();
        g.host = r.str();
        g.players = (int)r.u8();
        g.port = (int)r.u16();
        if (r.bad) continue;
        // the same game answering on 127.0.0.1 and on the network: show it once, with the network address
        uint32_t addr = ip == 0x7F000001 ? localAddress() : ip;
        g.address = ipText(addr);
        g.code = encodeCode(addr, (uint16_t)g.port);
        bool have = false;
        for (GameInfo& o : games) if (o.code == g.code) { o = g; have = true; }
        if (!have) games.push_back(g);
    }
}

} // namespace net
