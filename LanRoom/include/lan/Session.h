#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace lan {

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
};

struct Config {
    std::string contentVersion;
    std::vector<std::string> characters;
};

// Only the host needs a Battle. Empty result = accepted. A rejected command
// must return a short error code and leave the engine unchanged.
class Battle {
public:
    virtual ~Battle() = default;
    virtual std::string start(const std::array<Player, 2>& players) = 0;
    virtual std::string act(Seat actor, const std::string& command) = 0;
    virtual bool finished() const = 0;
    virtual std::string viewFor(Seat viewer) const = 0;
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
    bool act(const std::string& command);

    const Snapshot& state() const;
    std::uint16_t port() const;
    std::string takeNotice();  // Last unread error or disconnect reason.

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

const char* phaseName(Phase phase);

}  // namespace lan
