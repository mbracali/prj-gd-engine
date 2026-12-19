// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "net/net_socket.h"

// Online face-off (docs/online.md): two players, one TCP connection (over a
// VPN such as RadminVPN, a LAN, or a forwarded port).
//
// Nothing about the game's state crosses the wire. Each machine judges its
// own player's input at once and sends the *inputs* (fret down / up, strum,
// Star Power, whammy) stamped with the song clock; the other machine replays
// them on a second Player over the same chart. The rules are deterministic,
// so both machines reach the same scores, streaks and rock meters. Only about
// ten small messages a second cross the wire. The remote player is simulated
// `delayMs()` behind the local clock so inputs have arrived before they are
// needed.
//
// Added by the online face-off mod; not part of the original project.
namespace online {

constexpr uint16_t kDefaultPort = 28772;
constexpr uint16_t kProtocol = 8;  // 2: the setup carries the mode; the look (character) message. 3: the look also names the guitar and its skin. 4: the setlist. 5: co-op (mode 2) and the start message carries the shared input delay. 6: the song-clock watermark (kClock) that keeps the co-op simulations equal. 7: the look also carries the co-op part each player picked (guitar or bass / rhythm). 8: co-op Star Power waits 5 s for the partner's press (both simulations must apply the same rule)
constexpr size_t kMaxSetlist = 10;

enum class Role { Host, Guest };

// One song of the setlist and who put it there (0 the host, 1 the guest).
struct SetlistItem {
    std::string song;
    uint8_t owner = 0;
    bool operator==(const SetlistItem& o) const { return song == o.song && owner == o.owner; }
};
// The guest's request to the host, who keeps the list: add a song, or take off
// the last one the guest added.
struct SetlistReq {
    enum Op : uint8_t { Add = 0, RemoveLast = 1 };
    Op op = Add;
    std::string song;
};

// How a player appears on stage: the outfit (gh2.dta), the guitar and its
// skin (guitars.dta). Each empty is the song's own.
struct Look {
    std::string outfit, guitar, skin;
    uint8_t part = 0;  // the co-op part this player plays: 0 the guitar (lead), 1 the bass / rhythm
    bool operator==(const Look& o) const { return outfit == o.outfit && guitar == o.guitar && skin == o.skin && part == o.part; }
    bool operator!=(const Look& o) const { return !(*this == o); }
    bool empty() const { return outfit.empty() && guitar.empty() && skin.empty(); }
};

enum class State {
    Idle,       // nothing started
    Waiting,    // host: listening for the other player
    Connecting, // guest: reaching the host
    Handshake,  // connected, exchanging hellos
    Lobby,      // both sides know each other: songs, loading, play
    Closed,     // ended normally (the other side left)
    Failed,     // an error: error() says what
};

// One input of the remote player. `t` is the sender's song time in ms (before
// its calibration, which the receiver's Player adds again from hello()).
struct Input {
    enum class Kind : uint8_t { FretDown = 1, FretUp = 2, Strum = 3, StarPower = 4, WhammyKey = 5, WhammyValue = 6 };
    Kind kind = Kind::Strum;
    float t = 0;
    float value = 0;  // the fret (0..4); 1 / 0 for StarPower and WhammyKey down / up; the bar 0..1
};

struct Setup {
    std::string songId;
    int difficulty = 3;
    // 0: face-off (each player plays his own sections), 1: pro face-off (both
    // play every note).
    int mode = 0;
};

// Both players' charts, hashed after the song is loaded: the two discs must
// give the same notes.
// Also the settings that change how a player's inputs are judged, so the other
// machine replays them the same way: the controller type (0 guitar, 1 joypad),
// forgiving hammer-ons and the calibration.
struct Ready {
    uint32_t hash = 0;
    bool ok = true;
    std::string note;  // why not, when !ok
    uint8_t controller = 0;
    bool forgiving = false;
    float calibrationMs = 0;
};

struct Result {
    int32_t score = 0;
    int32_t notes = 0;
    int32_t longestStreak = 0;
};

class Session {
public:
    Session() = default;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Host: listens on `port`. Guest: connects to `host`:`port` (an IP address
    // such as the VPN's 26.x.x.x). Both return false with `error` set when it
    // cannot even start.
    bool host(uint16_t port, std::string& error);
    bool join(const std::string& host, uint16_t port, std::string& error);
    void close();

    // Call every frame: accepts, connects, reads, writes, answers pings.
    void poll();

    Role role() const { return role_; }
    State state() const { return state_; }
    bool connected() const { return state_ == State::Lobby; }
    bool failed() const { return state_ == State::Failed; }
    const std::string& error() const { return error_; }
    // A line for the lobby screen.
    std::string status() const;
    std::string peer() const { return peer_; }

    // What this side tells the other (before the lobby opens).
    void setLocalCalibrationMs(float ms) { localCalibrationMs_ = ms; }
    float remoteCalibrationMs() const { return remoteCalibrationMs_; }

    // ---- the clock (a ping every second; first estimate in under a second)
    bool clockReady() const { return samples_.size() >= 3; }
    double rttMs() const { return rttMs_; }
    double jitterMs() const { return jitterMs_; }
    // How far behind the local song clock the remote player is simulated.
    float delayMs() const;
    // The other machine's net::nowNs() minus ours.
    int64_t offsetNs() const { return offsetNs_; }
    uint64_t toLocalNs(uint64_t remoteNs) const { return uint64_t(int64_t(remoteNs) - offsetNs_); }

    // ---- match flow
    // Host -> guest: play this song at this difficulty.
    void sendSetup(const Setup& setup);
    std::optional<Setup> takeSetup();
    // Both: "my song is loaded, my chart hash is this".
    void sendReady(const Ready& ready);
    std::optional<Ready> takeReady();
    // Host: start in `inMs`. Returns the local net::nowNs() at which both
    // sides begin; the guest's copy arrives through takeStart().
    // `inputDelayMs` is the co-op simulation's delay, chosen by the host so both
    // machines judge both players at the same song time (see App::updateCoopSim).
    uint64_t sendStart(float inMs, float inputDelayMs = 0);
    std::optional<uint64_t> takeStart();
    float startDelayMs() const { return startDelayMs_; }  // the delay of the last start received
    // The delay the host proposes for a co-op song: the one-way trip, the jitter and a margin.
    float coopDelayMs() const;
    void sendAbort(const std::string& reason);
    std::optional<std::string> takeAbort();

    // The character, guitar and skin this player has picked, sent when they
    // change and when the lobby opens; the other side shows them on stage.
    void sendLook(const Look& look);
    const Look& remoteLook() const { return remoteLook_; }

    // The setlist: the host keeps it and sends the whole list when it changes;
    // the guest asks the host to change it.
    void sendSetlist(const std::vector<SetlistItem>& list);
    std::optional<std::vector<SetlistItem>> takeSetlist();
    void sendSetlistReq(const SetlistReq& req);
    std::optional<SetlistReq> takeSetlistReq();

    // ---- in the song
    void sendInput(const Input& in);
    std::vector<Input> takeInputs();
    void sendEnd(const Result& result);
    // Co-op: "every input of mine up to song time `t` has been sent". The wire keeps the order, so when this
    // arrives the inputs before it have too; the other machine simulates only up to it.
    void sendClock(float t);
    float remoteClock() const { return remoteClock_; }
    void resetRemoteClock() { remoteClock_ = -1e9f; }
    std::optional<Result> takeEnd();

    // Counters for the log / lobby.
    uint64_t bytesSent() const { return bytesSent_; }
    uint64_t bytesReceived() const { return bytesReceived_; }

private:
    enum Type : uint8_t {
        kHello = 1, kPing = 2, kPong = 3, kSetup = 4, kReady = 5, kStart = 6, kInput = 7, kEnd = 8, kAbort = 9, kBye = 10, kLook = 11, kSetlist = 12, kSetlistReq = 13, kClock = 14,
    };
    struct Sample {
        double rttMs;
        int64_t offsetNs;
    };

    void startConnection();
    void send(const std::vector<uint8_t>& payload);
    void flush();
    void readSome();
    void handle(const uint8_t* data, size_t size);
    void fail(const std::string& why);
    void sendHello();
    void sendPing();
    void note(const Sample& s);

    Role role_ = Role::Host;
    State state_ = State::Idle;
    std::string error_, peer_;
    net::TcpSocket listener_, sock_;
    std::vector<uint8_t> in_, out_;
    uint64_t startedNs_ = 0, lastRecvNs_ = 0, lastPingNs_ = 0;
    uint64_t bytesSent_ = 0, bytesReceived_ = 0;
    bool helloSent_ = false, helloSeen_ = false;
    float localCalibrationMs_ = 0, remoteCalibrationMs_ = 0;

    std::deque<Sample> samples_;
    double rttMs_ = 0, jitterMs_ = 0;
    float startDelayMs_ = 0;
    int64_t offsetNs_ = 0;

    std::optional<Setup> setup_;
    std::optional<Ready> ready_;
    std::optional<uint64_t> start_;
    std::optional<std::string> abort_;
    std::optional<Result> end_;
    std::vector<Input> inputs_;
    float remoteClock_ = -1e9f;
    Look remoteLook_;
    std::optional<std::vector<SetlistItem>> setlist_;
    std::deque<SetlistReq> setlistReq_;  // none lost when two arrive between two polls
};

// FNV-1a over a buffer, for the chart hashes.
uint32_t hashBytes(const void* data, size_t size, uint32_t seed = 2166136261u);

}  // namespace online
