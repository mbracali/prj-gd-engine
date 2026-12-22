// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "net/online.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace online {

namespace {

constexpr uint32_t kMagic = 0x4e324447;  // "GD2N"
constexpr size_t kMaxFrame = 1024;
constexpr uint64_t kConnectTimeoutNs = 15ull * 1000000000ull;
// The song loads (a second or two) without polling: be patient.
constexpr uint64_t kSilenceTimeoutNs = 20ull * 1000000000ull;

class Writer {
public:
    explicit Writer(uint8_t type) { buf_.push_back(type); }
    Writer& u8(uint8_t v) { return raw(&v, 1); }
    Writer& u16(uint16_t v) { return raw(&v, 2); }
    Writer& u32(uint32_t v) { return raw(&v, 4); }
    Writer& u64(uint64_t v) { return raw(&v, 8); }
    Writer& f32(float v) { return raw(&v, 4); }
    Writer& str(const std::string& s) {
        const size_t n = std::min<size_t>(s.size(), 200);
        u8(uint8_t(n));
        return raw(s.data(), n);
    }
    // The rest of the frame, as it is (a blob chunk).
    Writer& rest(const char* p, size_t n) { return raw(p, n); }
    std::vector<uint8_t>& bytes() { return buf_; }

private:
    // Little-endian on every platform the engine runs on (x86-64, ARM64).
    Writer& raw(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        buf_.insert(buf_.end(), b, b + n);
        return *this;
    }
    std::vector<uint8_t> buf_;
};

class Reader {
public:
    Reader(const uint8_t* d, size_t n) : d_(d), n_(n) {}
    bool ok() const { return ok_; }
    uint8_t u8() { uint8_t v = 0; return take(&v, 1), v; }
    uint16_t u16() { uint16_t v = 0; return take(&v, 2), v; }
    uint32_t u32() { uint32_t v = 0; return take(&v, 4), v; }
    uint64_t u64() { uint64_t v = 0; return take(&v, 8), v; }
    float f32() { float v = 0; return take(&v, 4), v; }
    std::string str() {
        const size_t n = u8();
        std::string s;
        if (ok_ && pos_ + n <= n_) s.assign(reinterpret_cast<const char*>(d_ + pos_), n), pos_ += n;
        else ok_ = false;
        return s;
    }
    std::string rest() {
        std::string s;
        if (ok_) s.assign(reinterpret_cast<const char*>(d_ + pos_), n_ - pos_), pos_ = n_;
        return s;
    }

private:
    void take(void* out, size_t n) {
        if (!ok_ || pos_ + n > n_) {
            ok_ = false;
            return;
        }
        std::memcpy(out, d_ + pos_, n);
        pos_ += n;
    }
    const uint8_t* d_;
    size_t n_, pos_ = 0;
    bool ok_ = true;
};

bool finite(float v) { return std::isfinite(v); }

// Time since `since`, never negative (a stamp may be newer than a clock read earlier in the frame).
uint64_t elapsed(uint64_t now, uint64_t since) { return now > since ? now - since : 0; }

}  // namespace

uint32_t hashBytes(const void* data, size_t size, uint32_t seed) {
    const auto* b = static_cast<const uint8_t*>(data);
    uint32_t h = seed;
    for (size_t i = 0; i < size; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}

// ---- starting and stopping

bool Session::host(uint16_t port, std::string& error) {
    close();
    role_ = Role::Host;
    if (!listener_.listen(port, error)) {
        error_ = error;
        state_ = State::Failed;
        return false;
    }
    state_ = State::Waiting;
    startedNs_ = lastRecvNs_ = net::nowNs();
    return true;
}

bool Session::join(const std::string& host, uint16_t port, std::string& error) {
    close();
    role_ = Role::Guest;
    if (!sock_.connectTo(host, port, error)) {
        error_ = error;
        state_ = State::Failed;
        return false;
    }
    state_ = State::Connecting;
    startedNs_ = lastRecvNs_ = net::nowNs();
    return true;
}

void Session::close() {
    if (state_ == State::Lobby && sock_.valid()) {
        // A goodbye, best effort: the peer then ends without an error.
        Writer w(kBye);
        send(w.bytes());
        flush();
    }
    listener_.close();
    sock_.close();
    in_.clear(), out_.clear();
    samples_.clear();
    rttMs_ = jitterMs_ = 0;
    offsetNs_ = 0;
    helloSent_ = helloSeen_ = false;
    setup_.reset(), ready_.reset(), start_.reset(), abort_.reset(), end_.reset();
    inputs_.clear();
    remoteLook_ = {};
    setlist_.reset(), setlistReq_.clear();
    peer_.clear();
    state_ = State::Idle;
    error_.clear();
}

void Session::fail(const std::string& why) {
    if (state_ == State::Failed) return;
    error_ = why;
    state_ = State::Failed;
    listener_.close();
    sock_.close();
}

std::string Session::status() const {
    switch (state_) {
    case State::Idle: return "Não conectado";
    case State::Waiting: return "Aguardando o outro jogador entrar...";
    case State::Connecting: return "Conectando...";
    case State::Handshake: return "Conectado, trocando saudações...";
    case State::Lobby: {
        char buf[128];
        if (!clockReady()) return "Conectado a " + peer_ + ", medindo a conexão...";
        std::snprintf(buf, sizeof buf, "Conectado a %s  (ping %.0f ms)", peer_.c_str(), rttMs_);
        return buf;
    }
    case State::Closed: return "O outro jogador saiu";
    case State::Failed: return error_;
    }
    return {};
}

float Session::delayMs() const {
    // Half the round trip, twice the jitter, plus a margin for the TCP stack and
    // the frame: late inputs are applied late, never lost, but the remote
    // player is judged only once its inputs are in.
    const double d = rttMs_ * 0.5 + jitterMs_ * 2.0 + 60.0;
    return float(std::clamp(d, 120.0, 600.0));
}

// The co-op delay: both machines simulate both players this far behind the song
// clock, so every input has arrived (the other's one-way trip and its jitter, plus
// a margin for the frame and the TCP stack). A whole number of milliseconds, as
// the host sends it.
float Session::coopDelayMs() const {
    const double d = rttMs_ * 0.5 + jitterMs_ * 3.0 + 90.0;
    return float(std::round(std::clamp(d, 150.0, 500.0)));
}

// ---- the wire

void Session::send(const std::vector<uint8_t>& payload) {
    if (!sock_.valid() || payload.empty() || payload.size() > kMaxFrame) return;
    const uint16_t n = uint16_t(payload.size());
    out_.push_back(uint8_t(n & 0xff));
    out_.push_back(uint8_t(n >> 8));
    out_.insert(out_.end(), payload.begin(), payload.end());
}

void Session::flush() {
    while (!out_.empty() && sock_.valid()) {
        const long n = sock_.send(out_.data(), out_.size());
        if (n < 0) {
            if (state_ == State::Lobby || state_ == State::Handshake) fail("the connection to the other player was lost");
            return;
        }
        if (n == 0) return;
        bytesSent_ += uint64_t(n);
        out_.erase(out_.begin(), out_.begin() + n);
    }
}

void Session::readSome() {
    uint8_t buf[2048];
    bool peerClosed = false;
    for (;;) {
        const long n = sock_.recv(buf, sizeof buf);
        if (n < 0) {
            // The peer closed: normal after a goodbye (parsed below), an error otherwise.
            peerClosed = true;
            break;
        }
        if (n == 0) break;
        bytesReceived_ += uint64_t(n);
        lastRecvNs_ = net::nowNs();
        in_.insert(in_.end(), buf, buf + n);
    }
    size_t pos = 0;
    while (in_.size() - pos >= 2 && state_ != State::Failed && state_ != State::Closed) {
        const size_t len = size_t(in_[pos]) | size_t(in_[pos + 1]) << 8;
        if (len == 0 || len > kMaxFrame) {
            fail("o outro jogador enviou algo que esta versão não entende");
            return;
        }
        if (in_.size() - pos - 2 < len) break;
        handle(in_.data() + pos + 2, len);
        pos += 2 + len;
    }
    in_.erase(in_.begin(), in_.begin() + long(pos));
    if (peerClosed && (state_ == State::Lobby || state_ == State::Handshake)) fail("the connection to the other player was lost");
}

void Session::sendHello() {
    Writer w(kHello);
    w.u32(kMagic).u16(kProtocol).u8(role_ == Role::Host ? 0 : 1).f32(localCalibrationMs_);
    send(w.bytes());
    helloSent_ = true;
}

void Session::sendPing() {
    Writer w(kPing);
    w.u64(net::nowNs());
    send(w.bytes());
    lastPingNs_ = net::nowNs();
}

void Session::note(const Sample& s) {
    samples_.push_back(s);
    if (samples_.size() > 16) samples_.pop_front();
    // The offset from the quickest round trip (the least queueing); the RTT as
    // the median, the jitter as the mean deviation from it.
    const Sample* best = &samples_.front();
    std::vector<double> rtts;
    for (const Sample& x : samples_) {
        if (x.rttMs < best->rttMs) best = &x;
        rtts.push_back(x.rttMs);
    }
    std::sort(rtts.begin(), rtts.end());
    rttMs_ = rtts[rtts.size() / 2];
    double dev = 0;
    for (double r : rtts) dev += std::fabs(r - rttMs_);
    jitterMs_ = dev / double(rtts.size());
    offsetNs_ = best->offsetNs;
}

// A song id as the song list holds them: letters, digits, '_' and '-'.
static bool plainSong(const std::string& s) {
    if (s.empty() || s.size() > 40) return false;
    for (char ch : s)
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
    return true;
}

void Session::handle(const uint8_t* data, size_t size) {
    Reader r(data + 1, size - 1);
    switch (data[0]) {
    case kHello: {
        const uint32_t magic = r.u32();
        const uint16_t version = r.u16();
        r.u8();  // the peer's role
        const float cal = r.f32();
        if (!r.ok() || magic != kMagic) return fail("isso não é um jogo Guitar Dream: confira o endereço IP e a porta");
        if (version != kProtocol)
            return fail("o outro jogador tem outra versão do modo online: os dois precisam do mesmo programa");
        remoteCalibrationMs_ = finite(cal) ? std::clamp(cal, -500.0f, 500.0f) : 0.0f;
        helloSeen_ = true;
        if (!helloSent_) sendHello();
        if (state_ == State::Handshake) {
            state_ = State::Lobby;
            sendPing();
        }
        break;
    }
    case kPing: {
        const uint64_t t0 = r.u64();
        if (!r.ok()) break;
        Writer w(kPong);
        w.u64(t0).u64(net::nowNs());
        send(w.bytes());
        break;
    }
    case kPong: {
        const uint64_t t0 = r.u64(), t1 = r.u64();
        const uint64_t t2 = net::nowNs();
        if (!r.ok() || t2 < t0) break;
        // The remote clock read t1 halfway through the round trip.
        const int64_t mid = int64_t(t0) + int64_t(t2 - t0) / 2;
        note({double(t2 - t0) / 1e6, int64_t(t1) - mid});
        break;
    }
    case kSetup: {
        Setup s;
        s.difficulty = r.u8();
        s.songId = r.str();
        s.mode = r.u8();
        if (r.ok() && s.difficulty < 4 && s.mode < 3) setup_ = s;
        break;
    }
    case kLook: {
        Look l;
        l.outfit = r.str(), l.guitar = r.str(), l.skin = r.str();
        l.part = r.u8();
        // Only what an outfit, guitar or skin name can hold: they are looked up in the game data.
        auto plain = [](const std::string& s) {
            bool ok = s.size() <= 40;
            for (char ch : s) ok = ok && ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_');
            return ok;
        };
        if (r.ok() && l.part < 2 && plain(l.outfit) && plain(l.guitar) && plain(l.skin)) remoteLook_ = l;
        break;
    }
    case kSetlist: {
        const uint8_t n = r.u8();
        std::vector<SetlistItem> list;
        bool ok = r.ok() && n <= kMaxSetlist;
        for (uint8_t i = 0; ok && i < n; ++i) {
            SetlistItem it;
            it.song = r.str();
            it.owner = r.u8();
            ok = r.ok() && it.owner < 2 && plainSong(it.song);
            list.push_back(it);
        }
        if (ok) setlist_ = std::move(list);
        break;
    }
    case kSetlistReq: {
        SetlistReq q;
        const uint8_t op = r.u8();
        q.song = r.str();
        if (r.ok() && op < 2 && (op == SetlistReq::RemoveLast || plainSong(q.song))) q.op = SetlistReq::Op(op), setlistReq_.push_back(q);
        break;
    }
    case kReady: {
        Ready x;
        x.ok = r.u8() != 0;
        x.hash = r.u32();
        x.controller = r.u8() ? 1 : 0;
        x.forgiving = r.u8() != 0;
        x.calibrationMs = r.f32();
        x.note = r.str();
        if (r.ok() && finite(x.calibrationMs)) {
            x.calibrationMs = std::clamp(x.calibrationMs, -500.0f, 500.0f);
            ready_ = x;
        }
        break;
    }
    case kStart: {
        const uint64_t remoteStart = r.u64();
        const float delay = r.f32();
        if (r.ok() && finite(delay)) startDelayMs_ = std::clamp(delay, 0.0f, 1000.0f), start_ = toLocalNs(remoteStart);
        break;
    }
    case kInput: {
        Input in;
        const uint8_t kind = r.u8();
        in.t = r.f32();
        in.value = r.f32();
        if (!r.ok() || kind < 1 || kind > 6 || !finite(in.t) || !finite(in.value)) break;
        in.kind = Input::Kind(kind);
        if (inputs_.size() < 4096) inputs_.push_back(in);
        break;
    }
    case kClock: {
        const float t = r.f32();
        if (r.ok() && !std::isnan(t) && t > remoteClock_) remoteClock_ = t;
        break;
    }
    case kBlob: {
        // kind, total size, offset, then the chunk. A chunk at offset 0 starts a new blob.
        const uint8_t kind = r.u8();
        const uint32_t total = r.u32(), off = r.u32();
        std::string chunk = r.rest();
        if (!r.ok() || total > (1u << 20)) break;
        if (off == 0) blobBuf_.clear(), blobKind_ = kind, blobTotal_ = total;
        if (kind != blobKind_ || total != blobTotal_ || off != blobBuf_.size() || off + chunk.size() > total) break;
        blobBuf_ += chunk;
        if (blobBuf_.size() == total) blob_ = std::make_pair(kind, std::move(blobBuf_)), blobBuf_.clear();
        break;
    }
    case kMenuStart: {
        MenuStart s;
        s.seed = r.u32();
        s.slot = r.u8();
        if (r.ok()) menuStart_ = s;
        break;
    }
    case kMenuInput:
    case kMenuLog: {
        MenuEvent e;
        e.seq = r.u32();
        e.action = r.u8();
        e.down = r.u8() != 0;
        e.player = r.u8();
        e.screen = r.str();
        if (!r.ok() || e.player > 1) break;
        auto& q = data[0] == kMenuInput ? menuInputs_ : menuLog_;
        if (q.size() < 4096) q.push_back(e);
        break;
    }
    case kMenuSync: {
        MenuSync s;
        s.screen = r.str();
        s.hash = r.u32();
        if (r.ok()) menuSync_ = s;
        break;
    }
    case kEnd: {
        Result x;
        x.score = int32_t(r.u32());
        x.notes = int32_t(r.u32());
        x.longestStreak = int32_t(r.u32());
        if (r.ok()) end_ = x;
        break;
    }
    case kAbort: {
        const std::string why = r.str();
        abort_ = r.ok() ? why : "o outro jogador cancelou";
        break;
    }
    case kBye:
        state_ = State::Closed;
        sock_.close();
        break;
    default: break;  // a newer message: ignored
    }
}

// ---- the frame

void Session::poll() {
    const uint64_t now = net::nowNs();
    switch (state_) {
    case State::Waiting: {
        net::TcpSocket s = listener_.accept();
        if (s.valid()) {
            peer_ = s.peer();
            sock_ = std::move(s);
            listener_.close();  // one opponent
            state_ = State::Handshake;
            lastRecvNs_ = now;
            sendHello();
        }
        break;
    }
    case State::Connecting: {
        std::string err;
        switch (sock_.connected(err)) {
        case net::TcpSocket::Connect::Pending:
            if (elapsed(now, startedNs_) > kConnectTimeoutNs)
                fail("nobody answered at that address: is the host waiting, and are you both on the same VPN network?");
            break;
        case net::TcpSocket::Connect::Failed: fail(err); break;
        case net::TcpSocket::Connect::Done:
            peer_ = sock_.peer();
            state_ = State::Handshake;
            lastRecvNs_ = now;
            sendHello();
            break;
        }
        break;
    }
    case State::Handshake:
    case State::Lobby:
        readSome();
        if (state_ == State::Handshake || state_ == State::Lobby) {
            // Quick pings at first (a clock estimate within a second), then one a second.
            if (state_ == State::Lobby) {
                const uint64_t gap = samples_.size() < 8 ? 150000000ull : 1000000000ull;
                if (elapsed(now, lastPingNs_) >= gap) sendPing();
            }
            if (elapsed(now, lastRecvNs_) > kSilenceTimeoutNs) fail("o outro jogador parou de responder");
            flush();
        }
        break;
    default: break;
    }
}

// ---- match flow

void Session::sendSetup(const Setup& s) {
    Writer w(kSetup);
    w.u8(uint8_t(std::clamp(s.difficulty, 0, 3))).str(s.songId).u8(uint8_t(std::clamp(s.mode, 0, 2)));
    send(w.bytes());
    flush();
}

std::optional<Setup> Session::takeSetup() {
    auto v = std::move(setup_);
    setup_.reset();
    return v;
}

void Session::sendLook(const Look& look) {
    Writer w(kLook);
    w.str(look.outfit);
    w.str(look.guitar);
    w.str(look.skin);
    w.u8(look.part > 1 ? 1 : look.part);
    send(w.bytes());
    flush();
}

void Session::sendSetlist(const std::vector<SetlistItem>& list) {
    Writer w(kSetlist);
    const size_t n = std::min(list.size(), kMaxSetlist);
    w.u8(uint8_t(n));
    for (size_t i = 0; i < n; ++i) w.str(list[i].song), w.u8(list[i].owner);
    send(w.bytes());
    flush();
}

std::optional<std::vector<SetlistItem>> Session::takeSetlist() {
    auto v = std::move(setlist_);
    setlist_.reset();
    return v;
}

void Session::sendSetlistReq(const SetlistReq& req) {
    Writer w(kSetlistReq);
    w.u8(uint8_t(req.op));
    w.str(req.song);
    send(w.bytes());
    flush();
}

std::optional<SetlistReq> Session::takeSetlistReq() {
    if (setlistReq_.empty()) return std::nullopt;
    SetlistReq v = setlistReq_.front();
    setlistReq_.pop_front();
    return v;
}

void Session::sendReady(const Ready& x) {
    Writer w(kReady);
    w.u8(x.ok ? 1 : 0).u32(x.hash).u8(x.controller).u8(x.forgiving ? 1 : 0).f32(x.calibrationMs).str(x.note);
    send(w.bytes());
    flush();
}

std::optional<Ready> Session::takeReady() {
    auto v = std::move(ready_);
    ready_.reset();
    return v;
}

uint64_t Session::sendStart(float inMs, float inputDelayMs) {
    const uint64_t at = net::nowNs() + uint64_t(std::max(0.0f, inMs) * 1e6f);
    Writer w(kStart);
    w.u64(at).f32(std::clamp(inputDelayMs, 0.0f, 1000.0f));
    send(w.bytes());
    flush();
    return at;
}

std::optional<uint64_t> Session::takeStart() {
    auto v = start_;
    start_.reset();
    return v;
}

void Session::sendAbort(const std::string& reason) {
    Writer w(kAbort);
    w.str(reason);
    send(w.bytes());
    flush();
}

std::optional<std::string> Session::takeAbort() {
    auto v = std::move(abort_);
    abort_.reset();
    return v;
}

void Session::sendInput(const Input& in) {
    Writer w(kInput);
    w.u8(uint8_t(in.kind)).f32(in.t).f32(in.value);
    send(w.bytes());
    flush();  // at once: this is the latency-critical message
}

std::vector<Input> Session::takeInputs() {
    std::vector<Input> v;
    v.swap(inputs_);
    return v;
}

void Session::sendBlob(uint8_t kind, const std::string& data) {
    constexpr size_t kChunk = 900;
    const uint32_t total = uint32_t(std::min<size_t>(data.size(), 1u << 20));
    size_t off = 0;
    do {
        const size_t n = std::min<size_t>(kChunk, total - off);
        Writer w(kBlob);
        w.u8(kind).u32(total).u32(uint32_t(off)).rest(data.data() + off, n);
        send(w.bytes());
        off += n;
    } while (off < total);
    flush();
}

std::optional<std::pair<uint8_t, std::string>> Session::takeBlob() {
    auto v = std::move(blob_);
    blob_.reset();
    return v;
}

void Session::sendMenuStart(const MenuStart& s) {
    Writer w(kMenuStart);
    w.u32(s.seed).u8(s.slot);
    send(w.bytes());
    flush();
}

std::optional<MenuStart> Session::takeMenuStart() {
    auto v = menuStart_;
    menuStart_.reset();
    return v;
}

namespace {
void writeEvent(Writer& w, const MenuEvent& e) {
    w.u32(e.seq).u8(e.action).u8(e.down ? 1 : 0).u8(e.player).str(e.screen);
}
}  // namespace

void Session::sendMenuInput(const MenuEvent& e) {
    Writer w(kMenuInput);
    writeEvent(w, e);
    send(w.bytes());
    flush();
}

std::vector<MenuEvent> Session::takeMenuInputs() {
    std::vector<MenuEvent> v;
    v.swap(menuInputs_);
    return v;
}

void Session::sendMenuLog(const MenuEvent& e) {
    Writer w(kMenuLog);
    writeEvent(w, e);
    send(w.bytes());
    flush();
}

std::vector<MenuEvent> Session::takeMenuLog() {
    std::vector<MenuEvent> v;
    v.swap(menuLog_);
    return v;
}

void Session::sendMenuSync(const std::string& screen, uint32_t hash) {
    Writer w(kMenuSync);
    w.str(screen).u32(hash);
    send(w.bytes());
    flush();
}

std::optional<Session::MenuSync> Session::takeMenuSync() {
    auto v = std::move(menuSync_);
    menuSync_.reset();
    return v;
}

void Session::sendClock(float t) {
    Writer w(kClock);
    w.f32(t);
    send(w.bytes());
    flush();
}

void Session::sendEnd(const Result& x) {
    Writer w(kEnd);
    w.u32(uint32_t(x.score)).u32(uint32_t(x.notes)).u32(uint32_t(x.longestStreak));
    send(w.bytes());
    flush();
}

std::optional<Result> Session::takeEnd() {
    auto v = end_;
    end_.reset();
    return v;
}

}  // namespace online
