#include "lan/Session.h"
#include "Tcp.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <sstream>
#include <utility>

namespace lan {
namespace {
using Clock = std::chrono::steady_clock;
using net::Status;

static_assert(maxPayloadBytes == net::maxLine - 256,
              "lan::maxPayloadBytes must match net::maxLine - 256");

bool parseRevision(const std::string& token, std::uint64_t& value) {
    if (token.empty()) return false;
    value = 0;
    for (char c : token) {
        if (c < '0' || c > '9') return false;
        const unsigned digit = c - '0';
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) return false;
        value = value * 10 + digit;
    }
    return value != 0;
}

bool inBattle(Phase phase) {
    return phase == Phase::Playing || phase == Phase::Finished;
}

std::string encodeState(const Snapshot& state, const std::string& view) {
    std::string line = "STATE " + std::to_string(state.revision) + " " + phaseName(state.phase);
    for (const auto& player : state.players) {
        line += " " + (player.character.empty() ? "-" : player.character);
        line += player.ready ? " 1" : " 0";
    }
    if (!view.empty()) line += " " + view;
    return line;
}
}  // namespace

const char* phaseName(Phase phase) {
    switch (phase) {
        case Phase::Offline: return "offline";
        case Phase::Connecting: return "connecting";
        case Phase::Waiting: return "waiting";
        case Phase::Lobby: return "lobby";
        case Phase::Playing: return "playing";
        case Phase::Finished: return "finished";
    }
    return "unknown";
}

bool isValidId(const std::string& id) {
    return !id.empty() && id.size() <= 48 && id != "-" &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")
               == std::string::npos;
}

bool isValidPayload(const std::string& data) {
    return !data.empty() && data.size() <= maxPayloadBytes &&
           data.find_first_of("\n\r\0", 0, 3) == std::string::npos;
}

struct Session::Impl {
    Config config;
    net::Socket listener;
    net::Socket peer;
    net::Socket overflow;
    Clock::time_point overflowDeadline;
    bool refusing = false;
    std::uint16_t port = 0;
    Battle* battle = nullptr;  // Non-owning, host only.
    Snapshot state;
    std::uint64_t activeEpoch = 0;
    std::uint64_t epochStartRevision = 0;
    std::string notice;
    bool connecting = false;
    bool joined = false;
    bool pending = false;
    std::string guestKey;
    Clock::time_point approvalDeadline;

    bool reserved() const {
        return listener.valid() && !joined && !guestKey.empty() && inBattle(state.phase);
    }
    Clock::time_point lastReceive;
    Clock::time_point lastHeartbeat;

    explicit Impl(Config settings) : config(std::move(settings)) {}

    bool fail(const std::string& reason) {
        notice = reason;
        return false;
    }

    bool allowed(const std::string& id) const {
        const auto& ids = config.characters;
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    }

    bool usable() const {
        return isValidId(config.contentVersion) && !config.characters.empty() &&
               (config.rejoinKey.empty() || isValidId(config.rejoinKey)) &&
               std::all_of(config.characters.begin(), config.characters.end(), isValidId);
    }

    void reset() {
        listener.close();
        peer.close();
        overflow.close();
        refusing = false;
        battle = nullptr;
        port = 0;
        state = Snapshot{};
        activeEpoch = 0;
        epochStartRevision = 0;
        joined = connecting = pending = false;
        guestKey.clear();
        notice.clear();
    }

    void disconnect(const std::string& reason) {
        if (!listener.valid()) {
            reset();
        } else {
            peer.close();
            pending = false;
            if (joined && !guestKey.empty() && state.phase == Phase::Playing) {
                // Keep both seats and the live engine. Only the host can act until approval.
                state.countdown = -1;
            } else if (joined) {
                guestKey.clear();
                state.players[1] = Player{};
                state.players[0].ready = false;
                state.phase = Phase::Waiting;
                state.countdown = -1;
                state.battleView.clear();
                activeEpoch = 0;
                epochStartRevision = 0;
                ++state.revision;
            }
            joined = false;
        }
        notice = reason;
    }

    bool sendLine(const std::string& line) {
        if (peer.queue(line)) return true;
        disconnect("send_queue_full");
        return false;
    }

    void resetLobby() {
        state.phase = Phase::Lobby;
        state.battleView.clear();
        for (auto& player : state.players) player.ready = false;
    }

    bool publish(std::string guestView = {}) {
        state.countdown = -1;
        bool invalidView = false;
        if (inBattle(state.phase)) {
            state.battleView = battle->viewFor(Seat::Host);
            if (guestView.empty()) guestView = battle->viewFor(Seat::Guest);
            if (!isValidPayload(state.battleView) || !isValidPayload(guestView)) {
                // The engine may already have committed the action. Never let
                // either seat continue from a stale or partially encoded state.
                resetLobby();
                guestView.clear();
                invalidView = true;
            }
        }
        ++state.revision;
        if (state.phase == Phase::Playing && battle != nullptr) {
            const auto epoch = battle->actionEpoch();
            if (epoch == 0) {
                activeEpoch = 0;
                epochStartRevision = state.revision;
            } else if (epoch != activeEpoch || epochStartRevision == 0) {
                activeEpoch = epoch;
                epochStartRevision = state.revision;
            }
        } else {
            activeEpoch = 0;
            epochStartRevision = 0;
        }
        if (joined && !sendLine(encodeState(state, guestView))) return false;
        if (invalidView) {
            if (joined && !sendLine("ERR invalid_battle_view")) return false;
            return fail("invalid_battle_view");
        }
        return true;
    }

    // Both local and remote players enter here. The socket determines the seat.
    bool apply(Seat seat, const std::string& command) {
        auto reject = [&](const std::string& reason) {
            const std::string code = isValidId(reason) ? reason : "rejected";
            if (seat == Seat::Guest) sendLine("ERR " + code);
            else fail(code);
            return false;
        };
        auto& player = state.players[seat == Seat::Host ? 0 : 1];
        if (command.compare(0, 4, "ACT ") == 0) {
            if (state.phase != Phase::Playing) return reject("not_playing");
            const auto split = command.find(' ', 4);
            std::uint64_t revision;
            if (split == std::string::npos ||
                !parseRevision(command.substr(4, split - 4), revision) ||
                !isValidPayload(command.substr(split + 1))) return reject("bad_action");
            if (revision < epochStartRevision || revision > state.revision)
                return reject("stale_action");
            const auto error = battle->act(seat, command.substr(split + 1));
            if (!error.empty()) return reject(error);
            if (battle->finished()) state.phase = Phase::Finished;
        } else if (command == "START") {
            if (seat != Seat::Host) return reject("host_only");
            if (state.phase != Phase::Lobby || !state.players[0].ready || !state.players[1].ready)
                return reject("not_ready");
            const auto error = battle->start(state.players);
            if (!error.empty()) return reject(error);
            activeEpoch = 0;
            epochStartRevision = 0;
            state.phase = battle->finished() ? Phase::Finished : Phase::Playing;
        } else {
            if (inBattle(state.phase)) return reject("room_locked");
            if (command.compare(0, 5, "PICK ") == 0) {
                const auto id = command.substr(5);
                if (!allowed(id)) return reject("unknown_character");
                if (id == player.character) return true;
                player.character = id;
                player.ready = false;
            } else if (command == "READY 0" || command == "READY 1") {
                if (state.phase != Phase::Lobby) return reject("waiting_for_guest");
                if (player.character.empty()) return reject("pick_first");
                const bool ready = command.back() == '1';
                if (player.ready == ready) return true;
                player.ready = ready;
            } else {
                return reject("bad_command");
            }
        }
        return publish();
    }

    bool submit(const std::string& command) {
        if (listener.valid()) return apply(Seat::Host, command);
        if (!joined) return fail("not_connected");
        return sendLine(command);
    }

    bool readState(const std::string& line) {
        std::istringstream stream(line);
        Snapshot next;
        std::string type, revision, phase;
        if (!(stream >> type >> revision >> phase) || type != "STATE" ||
            !parseRevision(revision, next.revision)) return false;
        if (phase == "lobby") next.phase = Phase::Lobby;
        else if (phase == "playing") next.phase = Phase::Playing;
        else if (phase == "finished") next.phase = Phase::Finished;
        else return false;
        for (auto& player : next.players) {
            std::string id, ready;
            if (!(stream >> id >> ready) || (ready != "1" && ready != "0")) return false;
            if (id != "-" && !allowed(id)) return false;
            if (id != "-") player.character = id;
            player.ready = ready == "1";
            if (player.ready && player.character.empty()) return false;
            if (inBattle(next.phase) && !player.ready) return false;
        }
        if (inBattle(next.phase)) {
            if (stream.get() != ' ' || !std::getline(stream, next.battleView) ||
                !isValidPayload(next.battleView)) return false;
        } else if (!stream.eof()) return false;
        if (!joined && next.phase != (pending ? Phase::Playing : Phase::Lobby)) return false;
        pending = false;
        if (next.revision > state.revision) state = std::move(next);
        joined = true;
        return true;
    }

    std::string greeting() const { return "JOIN 1 " + config.contentVersion; }

    void refuse(const std::string& code) {
        peer.queue("ERR " + code);
        peer.flush();
        disconnect(code);
    }

    void greet(const std::string& line) {
        const auto prefix = greeting();
        std::string key;
        if (!config.rejoinKey.empty() && line.compare(0, prefix.size() + 1, prefix + " ") == 0)
            key = line.substr(prefix.size() + 1);
        if (config.rejoinKey.empty() ? line != prefix : !isValidId(key))
            return refuse("version_mismatch");
        if (reserved()) {
            if (state.phase != Phase::Playing) return refuse("not_playing");
            if (key != guestKey) return refuse("seat_reserved");
            pending = true;
            approvalDeadline = Clock::now() + std::chrono::seconds(30);
            sendLine("REJOIN_PENDING");
            return;
        }
        guestKey = key;
        joined = true;
        state.phase = Phase::Lobby;
        publish();
    }

    void receive(const std::string& line) {
        lastReceive = Clock::now();
        if ((joined || pending) && line == "PING") return;
        if (listener.valid()) {
            if (joined) {
                apply(Seat::Guest, line);
            } else if (pending) {
                refuse("awaiting_approval");
            } else {
                greet(line);
            }
        } else if (!joined && !pending && !config.rejoinKey.empty() && line == "REJOIN_PENDING") {
            pending = true;
        } else if (joined && line.compare(0, 6, "CLOCK ") == 0) {
            std::istringstream input(line.substr(6));
            std::uint64_t revision;
            int seconds;
            if (!(input >> revision >> seconds) || !input.eof() || seconds < 0 || seconds > 60) {
                disconnect("bad_snapshot");
            } else if (state.phase == Phase::Playing && revision == state.revision) {
                state.countdown = seconds;
            }
        } else if (line.compare(0, 4, "ERR ") == 0 && isValidId(line.substr(4))) {
            if (joined) notice = line.substr(4);
            else disconnect(line.substr(4));
        } else if (!readState(line)) {
            disconnect("bad_snapshot");
        }
    }

    void acceptGuest() {
        const auto now = Clock::now();
        // Read the third client's greeting before closing. Closing with unread
        // input can reset TCP and discard the room_full reply on Windows.
        if (overflow.valid()) {
            if (!refusing) {
                std::string greetingLine;
                const auto status = overflow.readLine(greetingLine);
                if (status == Status::Ok) {
                    refusing = overflow.queue("ERR room_full");
                } else if (status != Status::Pending) {
                    overflow.close();
                }
            }
            if (now >= overflowDeadline || (refusing && overflow.flush() != Status::Pending))
                overflow.close();
        }
        if (!peer.valid()) {
            if (listener.acceptOne(peer)) lastHeartbeat = lastReceive = Clock::now();
        } else if (listener.acceptOne(overflow)) {
            refusing = false;
            overflowDeadline = now + std::chrono::seconds(2);
        }
    }

    void poll() {
        if (listener.valid()) acceptGuest();
        if (!peer.valid()) return;
        const auto now = Clock::now();
        if (pending && listener.valid() && now >= approvalDeadline) {
            refuse("rejoin_timeout");
            return;
        }
        if (now - lastReceive > std::chrono::seconds(joined || pending ? 12 : 5)) {
            disconnect(joined || pending ? "peer_timeout" : (connecting ? "connect_timeout" : "join_timeout"));
            return;
        }
        if (connecting) {
            const auto status = peer.checkConnect();
            if (status == Status::Pending) return;
            if (status != Status::Ok) {
                disconnect("connect_failed");
                return;
            }
            connecting = false;
            if (!sendLine(greeting() + (config.rejoinKey.empty() ? "" : " " + config.rejoinKey))) return;
        }
        if ((joined || pending) && now - lastHeartbeat >= std::chrono::seconds(2)) {
            lastHeartbeat = now;
            if (!sendLine("PING")) return;
        }
        for (int count = 0; count < 16 && peer.valid(); ++count) {
            std::string line;
            const auto status = peer.readLine(line);
            if (status == Status::Pending) break;
            if (status != Status::Ok) {
                disconnect(status == Status::TooLong ? "line_too_long" : "peer_closed");
                return;
            }
            // Deliver every battle revision to the UI, even when TCP coalesces
            // several frames or the peer closes just after the final result.
            const auto before = state.revision;
            receive(line);
            if (state.revision != before && inBattle(state.phase)) break;
        }
        if (peer.valid()) {
            const auto status = peer.flush();
            if (status == Status::Error || status == Status::Closed) disconnect("send_failed");
        }
    }
};

Session::Session(Config config) : impl_(new Impl(std::move(config))) {}
Session::~Session() = default;

bool Session::host(std::uint16_t port, Battle& battle) {
    auto& room = *impl_;
    if (room.state.phase != Phase::Offline) return room.fail("already_active");
    if (!room.usable()) return room.fail("bad_config");
    room.reset();
    if (!room.listener.listenOn(port)) return room.fail("listen_failed");
    room.port = port;
    room.battle = &battle;
    room.state.phase = Phase::Waiting;
    return room.publish();
}

bool Session::join(const std::string& ip, std::uint16_t port) {
    auto& room = *impl_;
    if (room.state.phase != Phase::Offline) return room.fail("already_active");
    if (!room.usable()) return room.fail("bad_config");
    room.reset();
    if (port == 0 || room.peer.connectTo(ip, port) == Status::Error) {
        room.disconnect("connect_failed");
        return false;
    }
    room.connecting = true;
    room.state.phase = Phase::Connecting;
    room.port = port;
    room.lastHeartbeat = room.lastReceive = Clock::now();
    return true;
}

void Session::poll() { impl_->poll(); }
void Session::leave() { impl_->reset(); }

bool Session::selectCharacter(const std::string& id) {
    if (!impl_->allowed(id)) return impl_->fail("unknown_character");
    return impl_->submit("PICK " + id);
}

bool Session::setReady(bool ready) {
    return impl_->submit(ready ? "READY 1" : "READY 0");
}

bool Session::startBattle() {
    if (!impl_->listener.valid()) return impl_->fail("host_only");
    return impl_->submit("START");
}

bool Session::returnToLobby() {
    if (!impl_->listener.valid()) return impl_->fail("host_only");
    if (impl_->state.phase != Phase::Finished) return impl_->fail("not_finished");
    if (impl_->reserved()) {
        impl_->reset();
        return true;
    }
    impl_->resetLobby();
    return impl_->publish();
}

bool Session::guestAbsent() const { return impl_->reserved(); }
bool Session::rejoinPending() const { return impl_->pending; }

bool Session::answerRejoin(bool accept) {
    auto& room = *impl_;
    if (!room.reserved() || !room.pending || room.state.phase != Phase::Playing) return false;
    if (!accept) {
        room.refuse("rejoin_declined");
        return true;
    }
    auto checkpoint = room.battle->resumeGuest();
    if (!isValidPayload(checkpoint)) {
        room.refuse("invalid_battle_view");
        return false;
    }
    room.pending = false;
    room.joined = true;
    room.epochStartRevision = 0;
    return room.publish(std::move(checkpoint));
}

bool Session::act(const std::string& command) {
    if (!isValidPayload(command)) return impl_->fail("bad_action");
    return impl_->submit("ACT " + std::to_string(state().revision) + " " + command);
}

bool Session::setCountdown(int seconds) {
    if (!isHost() || !impl_->joined || state().phase != Phase::Playing || seconds < 0 || seconds > 60)
        return false;
    if (seconds == state().countdown) return true;
    if (!impl_->sendLine("CLOCK " + std::to_string(state().revision) + " " +
                         std::to_string(seconds))) return false;
    impl_->state.countdown = seconds;
    return true;
}

const Snapshot& Session::state() const { return impl_->state; }
std::uint16_t Session::port() const { return impl_->port; }
bool Session::isHost() const { return impl_->listener.valid(); }
std::string Session::takeNotice() {
    std::string result;
    result.swap(impl_->notice);
    return result;
}

}  // namespace lan
