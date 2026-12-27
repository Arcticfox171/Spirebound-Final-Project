#include "lan/BattleProtocol.h"
#include "lan/Session.h"
#include "../src/RoomAddresses.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void pump(lan::Session& a, lan::Session& b, int ms = 60) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    do {
        a.poll();
        b.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < until);
}

// Concurrent-turn battle stub returning round as actionEpoch().
class SharedTurnBattle final : public lan::Battle {
public:
    bool overflowGuest = false;
    bool emptyHost = false;

    std::string start(const std::array<lan::Player, 2>&) override {
        round_ = 1;
        enemyHp_ = 10;
        ended_[0] = ended_[1] = false;
        plays_[0] = plays_[1] = 0;
        return {};
    }

    std::string act(lan::Seat actor, const std::string& command) override {
        if (finished()) return lan::battle_wire::error::kBattleAlreadyFinished;
        const int idx = actor == lan::Seat::Host ? 0 : 1;
        if (ended_[idx]) return lan::battle_wire::error::kTurnAlreadyEnded;

        lan::battle_wire::Command parsed;
        if (!lan::battle_wire::decodeCommand(command, parsed)) return "bad_action";
        if (parsed.kind == lan::battle_wire::CommandKind::EndTurn) {
            ended_[idx] = true;
            if (ended_[0] && ended_[1]) {
                ended_[0] = ended_[1] = false;
                ++round_;
            }
            return {};
        }
        if (parsed.cardInstanceId == 999) return "invalid description with spaces";
        ++plays_[idx];
        enemyHp_ = enemyHp_ > 2 ? enemyHp_ - 2 : 0;
        return {};
    }

    bool finished() const override { return enemyHp_ == 0; }

    std::uint64_t actionEpoch() const override { return finished() ? 0 : round_; }

    std::string viewFor(lan::Seat viewer) const override {
        if (overflowGuest && viewer == lan::Seat::Guest) return std::string(lan::maxPayloadBytes + 1, 'x');
        if (emptyHost && viewer == lan::Seat::Host) return {};
        return "r=" + std::to_string(round_) +
               " hp=" + std::to_string(enemyHp_) +
               " p=" + std::to_string(plays_[0]) + "," + std::to_string(plays_[1]) +
               " v=" + (viewer == lan::Seat::Host ? "1" : "2");
    }

private:
    std::uint64_t round_ = 0;
    int enemyHp_ = 10;
    bool ended_[2] = {false, false};
    int plays_[2] = {0, 0};
};

void testRoomAddresses() {
    using lan::net::networkLabel;
    using lan::net::addRoomAddress;
    const auto wsl = networkLabel(L"vEthernet (WSL (Hyper-V firewall))", false, false, true);
    check(wsl.empty(), "WSL adapter visible");
    check(networkLabel(L"vEthernet (Default Switch)", false, false, true).empty(),
          "Hyper-V default switch visible");
    check(networkLabel(L"VirtualBox Host-Only Ethernet Adapter", false, false, true).empty(),
          "host-only adapter visible");
    check(!networkLabel(L"vEthernet (External) Hyper-V Virtual Ethernet Adapter", true, false, true).empty(),
          "external Hyper-V LAN hidden");
    check(networkLabel(L"ZeroTier One", false, false, true) == "ZeroTier", "ZeroTier hidden");
    check(networkLabel(L"UU LanPlay", false, false, true) == "UU", "UU adapter hidden");
    const auto wifi = networkLabel(L"WLAN 2", true, true, false);
    const auto vpn = networkLabel(L"Tailscale Tunnel", false, false, false);
    std::vector<lan::RoomAddress> visible;
    addRoomAddress(visible, "172.17.240.1", wsl);
    addRoomAddress(visible, "127.0.0.1", wifi);
    addRoomAddress(visible, "169.254.1.1", wifi);
    addRoomAddress(visible, "100.80.1.10", wifi);
    addRoomAddress(visible, "100.80.1.10", wifi);
    addRoomAddress(visible, "100.80.1.11", vpn);
    addRoomAddress(visible, "172.17.240.1", "Ethernet");
    check(visible.size() == 3 && visible[0].network == "Wi-Fi" &&
          visible[1].network == "Tailscale" && visible[2].network == "Ethernet",
          "filter addresses by adapter, not subnet");
}

void testHelpers() {
    check(lan::isValidId("warrior_1.a-b"), "valid id rejected");
    check(!lan::isValidId(""), "empty id accepted");
    check(!lan::isValidId("-"), "dash id accepted");
    check(!lan::isValidId("bad id"), "space id accepted");
    check(!lan::isValidId(std::string(49, 'a')), "long id accepted");

    check(lan::isValidPayload("ok"), "valid payload rejected");
    check(!lan::isValidPayload(""), "empty payload accepted");
    check(!lan::isValidPayload("a\nb"), "newline payload accepted");
    check(!lan::isValidPayload("a\rb"), "cr payload accepted");
    check(!lan::isValidPayload(std::string(lan::maxPayloadBytes + 1, 'x')), "oversized payload accepted");
    check(lan::isValidPayload(std::string(lan::maxPayloadBytes, 'x')), "max payload rejected");
}

void testCommandCodec() {
    using namespace lan::battle_wire;
    Command cmd;

    check(encodeCommand(Command{CommandKind::EndTurn, 0, std::nullopt}) == "end", "encode end");
    check(decodeCommand("end", cmd) && cmd.kind == CommandKind::EndTurn, "decode end");

    check(encodeCommand(Command{CommandKind::PlayCard, 42, std::nullopt}) == "play 42", "encode untargeted");
    check(decodeCommand("play 42", cmd) && cmd.kind == CommandKind::PlayCard &&
              cmd.cardInstanceId == 42 && !cmd.targetId.has_value(),
          "decode untargeted");

    check(encodeCommand(Command{CommandKind::PlayCard, 108, 3u}) == "play 108 3", "encode targeted");
    check(decodeCommand("play 108 3", cmd) && cmd.kind == CommandKind::PlayCard &&
              cmd.cardInstanceId == 108 && cmd.targetId == 3u,
          "decode targeted");

    check(encodeCommand(Command{CommandKind::PlayCard, 0, std::nullopt}).empty(), "zero card rejected");
    check(encodeCommand(Command{CommandKind::PlayCard, 1, 0u}).empty(), "zero target rejected");

    check(!decodeCommand("", cmd), "empty command");
    check(!decodeCommand("play 0", cmd), "zero card decode");
    check(!decodeCommand("play 5 0", cmd), "zero target decode");
    check(!decodeCommand("play  5", cmd), "double space decode");
    check(!decodeCommand("play 5 3 extra", cmd), "extra token decode");
    check(!decodeCommand("play -1", cmd), "negative card decode");
    check(!decodeCommand("end ", cmd), "trailing space decode");
}

void testViewCodecAndBudget() {
    using namespace lan::battle_wire;

    View src;
    src.round = 2;
    src.battleRevision = 7;
    src.phase = Phase::PlayerTurn;
    src.outcome = Outcome::Undecided;
    src.viewerPlayerId = 2;
    src.rules = RulesView{3, 5, 10};

    PlayerView p1;
    p1.unit = UnitView{1, 38, 42, 6, 2, 50, 2, 1, 0, 1, 3, true, 0};
    p1.characterId = "ironclad";
    p1.energy = 1;
    p1.turnEnded = true;
    p1.attacksPlayedThisTurn = 2;
    p1.relics = {"burning_blood", "orichalcum"};
    p1.drawPileCount = 4;
    p1.handCount = 3;
    p1.discardPile = {{11, "strike+"}};
    p1.activePowers = {{15, "barricade"}, {16, "metallicize+"}};

    PlayerView p2;
    p2.unit = UnitView{2, 40, 40, 0, 0, 0, 0, 2, 0, 0, 0, false, 3};
    p2.characterId = "silent";
    p2.energy = 3;
    p2.turnEnded = false;
    p2.drawPileCount = 2;
    p2.drawPile = {{24, "defend"}, {25, "strike+"}};
    p2.handCount = 2;
    p2.hand = {{21, "poison_dart"}, {22, "quote\"slash\\line\n汉字"}};
    p2.exhaustPile = {{23, "burst"}};
    src.players = {p1, p2};

    EnemyView e1;
    e1.unit = UnitView{3, 55, 80, 4, 3, 0, 1, 0, 2, 1, 0, false, 0};
    e1.definitionId = "guardian";
    e1.phaseIndex = 1;
    e1.intent = EnemyIntentView{"heavy_slam", EnemyIntentType::Attack, {1, 2}, 12, {10, 15}};
    src.enemies = {e1};

    EventView ev1;
    ev1.sequence = 10;
    ev1.revision = 6;
    ev1.round = 2;
    ev1.kind = EventKind::DamageDealt;
    ev1.sourceId = 1;
    ev1.sourceCardInstanceId = 11;
    ev1.unitId = 3;
    ev1.v1 = 8;
    ev1.v2 = 3;
    ev1.v3 = 5;

    EventView ev2;
    ev2.sequence = 11;
    ev2.revision = 7;
    ev2.round = 2;
    ev2.kind = EventKind::EnemyIntentChanged;
    ev2.unitId = 3;
    ev2.intent = e1.intent;

    EventView ev3;
    ev3.sequence = 12;
    ev3.revision = 7;
    ev3.round = 2;
    ev3.kind = EventKind::StatusChanged;
    ev3.sourceId = 1;
    ev3.unitId = 3;
    ev3.statusType = StatusType::Vulnerable;
    ev3.v1 = 0;
    ev3.v2 = 2;

    EventView ev4;
    ev4.sequence = 13;
    ev4.revision = 7;
    ev4.round = 2;
    ev4.kind = EventKind::PowerActivated;
    ev4.unitId = 1;
    ev4.cardInstanceId = 15;
    ev4.text = "barricade";

    EventView ev5;
    ev5.sequence = 14;
    ev5.revision = 7;
    ev5.round = 2;
    ev5.kind = EventKind::AttackCountChanged;
    ev5.unitId = 1;
    ev5.v1 = 1;
    ev5.v2 = 2;

    EventView ev6;
    ev6.sequence = 15;
    ev6.revision = 7;
    ev6.round = 2;
    ev6.kind = EventKind::EnemyPhaseChanged;
    ev6.unitId = 3;
    ev6.v1 = 0;
    ev6.v2 = 1;

    EventView ev7;
    ev7.sequence = 16;
    ev7.revision = 7;
    ev7.round = 2;
    ev7.kind = EventKind::VictoryDecided;

    src.latestEventSequence = 16;
    src.recentEvents = {ev1, ev2, ev3, ev4, ev5, ev6, ev7};

    const std::string wire = encodeView(src);
    check(lan::isValidPayload(wire), "encoded view must be valid single-line payload");
    check(wire.find("\"k\":\"StatusChanged\"") != std::string::npos &&
              wire.find("\"st\":\"Vulnerable\"") != std::string::npos &&
              wire.find("\"k\":\"VictoryDecided\"") != std::string::npos,
          "wire events must use explicit event and status type names");

    View dst;
    check(decodeView(wire, dst), "decodeView failed");
    check(dst.version == protocolVersion && dst.round == 2 && dst.battleRevision == 7,
          "version/round/rev mismatch");
    check(dst.phase == Phase::PlayerTurn && dst.viewerPlayerId == 2, "phase/viewer mismatch");
    check(dst.players.size() == 2 && dst.players[0].hand.empty() && dst.players[0].handCount == 3,
          "ally hand privacy mismatch");
    check(dst.players[0].unit.strength == 2 && dst.players[0].unit.dexterity == 1 &&
              dst.players[0].unit.weak == 1 && dst.players[0].unit.metallicize == 3 &&
              dst.players[0].unit.barricade && dst.players[0].attacksPlayedThisTurn == 2 &&
              dst.players[0].activePowers.size() == 2 &&
              dst.players[0].activePowers[0].definitionId == "barricade",
          "p1 v2 fields mismatch");
    check(dst.players[1].unit.dexterity == 2 && dst.players[1].unit.noxiousFumes == 3 &&
              dst.players[1].drawPile.size() == 2 &&
              dst.players[1].drawPile[1].definitionId == "strike+",
          "p2 v2 fields / local drawPile mismatch");
    check(dst.players[1].hand.size() == 2 &&
              dst.players[1].hand[1].definitionId == "quote\"slash\\line\n汉字",
          "string escaping / UTF-8 roundtrip mismatch");
    check(dst.enemies.size() == 1 && dst.enemies[0].phaseIndex == 1 &&
              dst.enemies[0].unit.vulnerable == 2 && dst.enemies[0].intent.has_value() &&
              dst.enemies[0].intent->amount == 12 &&
              dst.enemies[0].intent->targetIds.size() == 2 &&
              dst.enemies[0].intent->estimatedDamageByTarget == std::vector<int>({10, 15}),
          "enemy v2 fields / intent mismatch");
    check(dst.latestEventSequence == 16 && dst.recentEvents.size() == 7, "events count mismatch");
    check(dst.recentEvents[0].v1 == 8 && dst.recentEvents[0].v2 == 3 && dst.recentEvents[0].v3 == 5,
          "damage event fields mismatch");
    check(dst.recentEvents[1].intent.has_value() && dst.recentEvents[1].intent->actionId == "heavy_slam" &&
              dst.recentEvents[1].intent->estimatedDamageByTarget == std::vector<int>({10, 15}),
          "intent event mismatch");
    check(dst.recentEvents[2].kind == EventKind::StatusChanged &&
              dst.recentEvents[2].statusType == StatusType::Vulnerable &&
              dst.recentEvents[2].v1 == 0 && dst.recentEvents[2].v2 == 2,
          "StatusChanged event mismatch");
    check(dst.recentEvents[3].kind == EventKind::PowerActivated &&
              dst.recentEvents[3].cardInstanceId == 15 && dst.recentEvents[3].text == "barricade",
          "PowerActivated event mismatch");
    check(dst.recentEvents[4].kind == EventKind::AttackCountChanged &&
              dst.recentEvents[4].v1 == 1 && dst.recentEvents[4].v2 == 2,
          "AttackCountChanged event mismatch");
    check(dst.recentEvents[5].kind == EventKind::EnemyPhaseChanged &&
              dst.recentEvents[5].v1 == 0 && dst.recentEvents[5].v2 == 1,
          "EnemyPhaseChanged event mismatch");
    check(dst.recentEvents[6].kind == EventKind::VictoryDecided, "VictoryDecided event mismatch");

    // Dropping even one event can desynchronize the shared combat animation.
    check(encodeView(src, wire.size()) == wire, "exact batch must fit");
    check(encodeView(src, wire.size() - 1).empty(), "partial event batch accepted");
    check(encodeView(src, 0).empty(), "zero budget accepted");
    View base = src;
    base.players[1].characterId.assign(lan::maxPayloadBytes, 'x');
    check(encodeView(base).empty(), "oversized required state accepted");

    // Malformed / unknown event or status name rejection.
    check(!decodeView("{bad json", dst), "malformed json accepted");
    check(!decodeView("{\"v\":1}", dst), "old protocol v1 accepted");
    check(!decodeView("{\"v\":999}", dst), "wrong version accepted");
    std::string badEvent = wire;
    const auto kPos = badEvent.find("\"StatusChanged\"");
    check(kPos != std::string::npos, "missing StatusChanged token");
    badEvent.replace(kPos, 15, "\"UnknownEvent\"");
    check(!decodeView(badEvent, dst), "unknown event name accepted");
    std::string badStatus = wire;
    const auto stPos = badStatus.find("\"Vulnerable\"");
    check(stPos != std::string::npos, "missing Vulnerable token");
    badStatus.replace(stPos, 12, "\"UnknownStatus\"");
    check(!decodeView(badStatus, dst), "unknown status name accepted");
}

void testConcurrentTurnSession() {
    lan::Config cfg{"battle-1", {"warrior", "mage"}};
    SharedTurnBattle battle;
    lan::Session host(cfg);
    lan::Session guest(cfg);

    check(!host.isHost() && !guest.isHost(), "offline sessions should not be host");
    check(host.host(0, battle), "host listen failed");
    check(host.isHost(), "host.isHost() should be true");
    check(guest.join("127.0.0.1", host.port()), "guest join failed");
    check(!guest.isHost(), "guest.isHost() should be false");
    pump(host, guest, 120);

    check(host.state().phase == lan::Phase::Lobby && guest.state().phase == lan::Phase::Lobby,
          "failed to enter lobby");
    check(host.selectCharacter("warrior"), "host pick");
    check(guest.selectCharacter("mage"), "guest pick");
    pump(host, guest, 80);
    check(host.setReady(true), "host ready");
    check(guest.setReady(true), "guest ready");
    pump(host, guest, 80);
    check(host.startBattle(), "host startBattle");
    pump(host, guest, 80);
    check(host.state().phase == lan::Phase::Playing && guest.state().phase == lan::Phase::Playing,
          "failed to start battle");

    // Both saw the initial round-1 revision. Host acts immediately (advancing revision)
    // WITHOUT polling guest yet; then guest submits based on the older round-1 revision.
    const auto round1StartRev = guest.state().revision;
    check(host.act("play 1 3"), "host concurrent play failed");
    check(host.state().revision == round1StartRev + 1, "host revision did not advance");
    // Guest has not polled host's update yet, so guest.act sends ACT <round1StartRev>.
    check(guest.state().revision == round1StartRev, "guest should still be on older revision");
    check(guest.act("play 2 3"), "guest queue concurrent play failed");
    pump(host, guest, 100);

    check(guest.takeNotice().empty(), "concurrent action in same round must not be rejected");
    check(host.state().battleView.find("p=1,1") != std::string::npos,
          "both host and guest concurrent plays should be applied");
    check(guest.state().battleView.find("p=1,1") != std::string::npos,
          "guest view did not sync concurrent plays");

    // Host rejects invalid error message with spaces -> normalized to "rejected" on host too.
    check(!host.act("play 999 3"), "invalid play should fail");
    check(host.takeNotice() == "rejected", "host error code should normalize to validId");

    // Advance from round 1 -> round 2: guest ends turn first, then host ends turn.
    check(guest.act("end"), "guest end turn");
    pump(host, guest, 80);
    check(host.state().battleView.find("r=1") != std::string::npos, "still round 1 before host ends");
    // Guest has NOT polled after host ends turn; guest tries to act with round-1 revision.
    check(host.act("end"), "host end turn advances to round 2");
    check(host.state().battleView.find("r=2") != std::string::npos, "expected round 2");
    check(guest.state().battleView.find("r=1") != std::string::npos, "guest still on round 1");
    check(guest.act("play 2 3"), "guest sends stale round-1 action");
    pump(host, guest, 100);

    check(guest.takeNotice() == "stale_action", "cross-round action must be rejected as stale_action");
    check(host.state().battleView.find("p=1,1") != std::string::npos,
          "stale cross-round action must not mutate battle");

    // Finish match, return to lobby, and verify rematch resets epoch cleanly.
    check(host.act("play 1 3"), "hit 3");
    check(host.act("play 1 3"), "hit 4");
    check(host.act("play 1 3"), "hit 5 -> win");
    pump(host, guest, 100);
    check(host.state().phase == lan::Phase::Finished && guest.state().phase == lan::Phase::Finished,
          "match should finish");
    check(host.returnToLobby(), "returnToLobby");
    pump(host, guest, 80);
    check(host.setReady(true) && guest.setReady(true), "rematch ready");
    pump(host, guest, 80);
    check(host.startBattle(), "rematch start");
    pump(host, guest, 80);
    check(host.state().battleView.find("r=1 hp=10") != std::string::npos, "rematch reset state");
    auto verifyRecovery = [&] {
        pump(host, guest, 100);
        check(host.state().revision == guest.state().revision, "lobby revisions differ");
        for (auto* session : {&host, &guest}) {
            const auto& state = session->state();
            check(state.phase == lan::Phase::Lobby && state.battleView.empty(),
                  "invalid snapshot must abort the match, keeping the connection");
            check(!state.players[0].ready && !state.players[1].ready &&
                      state.players[0].character == "warrior" && state.players[1].character == "mage",
                  "recovery must preserve picks and clear ready flags");
            check(session->takeNotice() == "invalid_battle_view", "missing view error");
        }
        check(host.setReady(true) && guest.setReady(true), "cannot ready after invalid view");
        pump(host, guest, 80);
    };
    battle.overflowGuest = true;
    check(guest.act("play 2 3"), "guest action should queue");
    verifyRecovery();
    battle.overflowGuest = false;
    battle.emptyHost = true;
    check(!host.startBattle(), "empty host view accepted");
    verifyRecovery();
    battle.emptyHost = false;
    check(host.startBattle(), "cannot restart after invalid snapshots");
    pump(host, guest, 100);
    check(guest.state().phase == lan::Phase::Playing && guest.state().battleView == "r=1 hp=10 p=0,0 v=2",
          "restart retained stale battle data");
    host.leave();
    guest.leave();
}

}  // namespace

int main() {
    try {
        testRoomAddresses();
        testHelpers();
        testCommandCodec();
        testViewCodecAndBudget();
        testConcurrentTurnSession();
        std::cout << "PASS codec, batch limits, concurrent turns, invalid view recovery and restart\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << "\n";
        return 1;
    }
}
