#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace lan {

constexpr std::size_t maxPayloadBytes = 65280;

enum class Seat { Host, Guest };
enum class Phase { Offline, Connecting, Waiting, Lobby, Playing, Finished };

struct Player {
    std::string character;
    bool ready = false;
};

struct Snapshot {
    Phase phase = Phase::Offline;
    std::uint64_t revision = 0;
    std::array<Player, 2> players;  // Host first. Waiting means seat 2 is vacant.
    std::string battleView;         // Only the current seat's view.
    int countdown = -1;             // Host warning in seconds, scoped to this revision.
};

struct Config {
    std::string contentVersion;
    std::vector<std::string> characters;
    // Empty disables reserved seats (including competitive games).
    std::string rejoinKey{};
};

// Only the host needs a Battle. Empty result = accepted. A rejected command
// must return a short error code and leave the engine unchanged.
class Battle {
public:
    virtual ~Battle() = default;
    virtual std::string start(const std::array<Player, 2>& players) = 0;
    virtual std::string act(Seat actor, const std::string& command) = 0;
    virtual bool finished() const = 0;
    // Called only on host approval. Returns a guest-specific recovery snapshot.
    virtual std::string resumeGuest() { return {}; }
    virtual std::string viewFor(Seat viewer) const = 0;
    // Monotonic barrier (e.g. battle round) for concurrent-turn engines.
    // Returning 0 (default) enforces exact revision == state.revision on ACT.
    // Returning a non-zero value accepts ACT revisions from the start of the
    // current epoch and rejects older revisions with "stale_action".
    virtual std::uint64_t actionEpoch() const { return 0; }
};

// Call all methods from the same thread. poll() does bounded, non-blocking work.
// A guest's successful method call means queued; only snapshots confirm changes.
class Session {
public:
    explicit Session(Config config);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // On the host, port 0 requests an OS-assigned port for tests.
    bool host(std::uint16_t port, Battle& battle);
    bool join(const std::string& ipv4, std::uint16_t port);
    void poll();
    void leave();

    bool selectCharacter(const std::string& id);
    bool setReady(bool ready);
    bool startBattle();
    bool returnToLobby();
    bool guestAbsent() const;
    bool rejoinPending() const;
    bool answerRejoin(bool accept);
    bool act(const std::string& command);
    bool setCountdown(int seconds); // Host only, does not republish battle events.

    const Snapshot& state() const;
    std::uint16_t port() const;
    bool isHost() const;
    std::string takeNotice();  // Last unread error or disconnect reason.

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct RoomAddress {
    std::string ip;
    std::string network;
};

std::vector<RoomAddress> localRoomAddresses();
std::vector<std::string> localIPv4Addresses();
const char* phaseName(Phase phase);
bool isValidId(const std::string& id);
bool isValidPayload(const std::string& data);

}  // namespace lan
