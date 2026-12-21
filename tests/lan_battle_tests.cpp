#include "ui/battle/LanBattleSession.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {

using lan::Phase;
using ui::CoopRoom;
using ui::LanBattleSession;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class Step, class Done>
void waitFor(Step step, Done done, const char* message) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    while (!done()) {
        check(std::chrono::steady_clock::now() < limit, message);
        step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

struct Pair {
    std::shared_ptr<CoopRoom> a = std::make_shared<CoopRoom>();
    std::shared_ptr<CoopRoom> b = std::make_shared<CoopRoom>();
    lan::Session& host = a->network;
    lan::Session& guest = b->network;

    Pair() {
        check(a->host(0), "listen");
        check(!guest.join("127.0.0.256", host.port()), "invalid IPv4");
        check(guest.join("127.0.0.1", host.port()), "join");
        sync(Phase::Lobby);
        check(!guest.startBattle() && !host.startBattle(), "premature start");
        host.takeNotice();
        guest.takeNotice();
    }

    void sync(Phase phase) {
        waitFor([&] { host.poll(); guest.poll(); }, [&] {
            return host.state().phase == phase && guest.state().phase == phase &&
                   host.state().revision == guest.state().revision;
        }, "room synchronization timed out");
    }

    void start(const char* first, const char* second) {
        check(host.selectCharacter(first) && guest.selectCharacter(second), "select");
        check(host.setReady(true) && guest.setReady(true), "ready");
        waitFor([&] { host.poll(); guest.poll(); },
                [&] { return host.state().players[1].ready; }, "guest ready");
        check(host.startBattle(), "start real engine");
        sync(Phase::Playing);
    }
};

void testRoom() {
    Pair pair;
    lan::Session extra({"spirebound-v2", {"ironclad", "silent"}});
    check(extra.join("127.0.0.1", pair.host.port()), "extra join");
    waitFor([&] { pair.host.poll(); extra.poll(); },
            [&] { return extra.state().phase == Phase::Offline; }, "full room");
    check(extra.takeNotice() == "room_full", "missing full room message");
    pair.guest.leave();
    waitFor([&] { pair.host.poll(); }, [&] { return pair.host.state().phase == Phase::Waiting; },
            "vacate seat");
    lan::Session outdated({"other-version", {"ironclad"}});
    check(outdated.join("127.0.0.1", pair.host.port()), "old version join");
    waitFor([&] { pair.host.poll(); outdated.poll(); },
            [&] { return outdated.state().phase == Phase::Offline; }, "refuse mismatch");
    check(outdated.takeNotice() == "version_mismatch", "version mismatch message");
}

void match(Pair& pair, bool fight) {
    LanBattleSession host(pair.a), guest(pair.b);
    check(host.getLocalPlayerId() == 1 && guest.getLocalPlayerId() == 2, "seat mapping");
    check(host.isMultiplayer() && guest.isMultiplayer(), "mode");
    check(host.getState().revision == 1 && guest.getState().revision == 1, "fresh engine");
    check(guest.findEnemyInfo("guardian") && host.findRelicInfo("burning_blood"),
          "content lookup");

    std::uint64_t last = guest.getLog().size();
    guest.setUpdateListener([&](const auto& state, const auto& batch) {
        for (const auto& e : batch) {
            check(e.sequence == ++last && e.revision == state.revision, "incorrect event batch");
        }
    });
    auto pump = [&] { host.poll(0); guest.poll(0); };
    auto sync = [&](std::uint64_t revision) {
        waitFor(pump, [&] { return host.getState().revision == revision &&
                                   guest.getState().revision == revision; }, "command not delivered");
        const auto& h = host.getState();
        const auto& g = guest.getState();
        check(h.outcome == g.outcome && h.round == g.round && h.phase == g.phase, "state mismatch");
        check(h.enemies[0].unit.hp == g.enemies[0].unit.hp &&
              h.enemies[0].phaseIndex == g.enemies[0].phaseIndex, "enemy mismatch");
        check(host.getLog().size() == guest.getLog().size() && last == guest.getLog().size(),
              "missing events");
        for (int i = 0; i < 2; ++i) {
            check(h.players[i].unit.hp == g.players[i].unit.hp &&
                  h.players[i].energy == g.players[i].energy, "player mismatch");
            const auto& ally = i ? h.players[i] : g.players[i];
            check(ally.hand.empty() && ally.drawPile.empty(), "ally hand leaked");
        }
    };
    sync(1);
    for (auto* session : {&host, &guest}) {
        const auto id = session->getLocalPlayerId();
        const auto& me = session->getState().players[id - 1];
        check(!me.hand.empty() && !me.drawPile.empty(), "own cards missing");
        check(me.hand.size() == (me.characterId == "silent" ? 7u : 5u), "starter relic");
        for (const auto& event : session->getLog()) {
            if (const auto* draw = std::get_if<battle::CardDrawn>(&event.data)) {
                check((draw->playerId == id) == !draw->card.definitionId.empty(), "private draw");
            }
        }
    }
    check(!guest.submitCommand({1, battle::EndTurn{}}).succeeded(), "seat spoof");
    battle::BattleError error = battle::BattleError::None;
    guest.setFeedbackListener([&](const auto& feedback) { error = feedback.error; });
    const auto stolen = host.getState().players[0].hand.front().id;
    check(guest.submitCommand({2, battle::PlayCard{stolen}}).succeeded(), "queue rejection");
    waitFor(pump, [&] { return error != battle::BattleError::None; }, "guest rejection");
    check(error == battle::BattleError::CardNotInHand && host.getState().revision == 1,
          "unauthorized play mutated state");

    for (int round = 0; round < 35 && !host.isFinished(); ++round) {
        if (fight) {
            for (auto* session : {&host, &guest}) {
                const auto id = session->getLocalPlayerId();
                const auto hand = session->getState().players[id - 1].hand;
                for (const auto& card : hand) {
                    if (host.isFinished()) break;
                    const auto& state = session->getState();
                    const auto info = session->findCardInfo(card.definitionId);
                    check(info.has_value(), "missing card");
                    if (info->type != battle::CardType::Attack ||
                        info->cost > state.players[id - 1].energy) continue;
                    const auto next = state.revision + 1;
                    check(session->submitCommand({id, battle::PlayCard{card.id, state.enemies[0].unit.id}})
                              .succeeded(), "attack");
                    sync(next);
                }
            }
        }
        if (host.isFinished()) break;
        // Both clients act on the same revision, without polling between them.
        const auto next = host.getState().revision + 2;
        for (auto* session : {&host, &guest}) {
            const auto id = session->getLocalPlayerId();
            if (session->getState().players[id - 1].unit.hp > 0)
                check(session->submitCommand({id, battle::EndTurn{}}).succeeded(), "end turn");
        }
        const auto& players = guest.getState().players;
        sync(next - (players[0].unit.hp == 0 || players[1].unit.hp == 0 ? 1 : 0));
    }
    check(host.isFinished() && guest.isFinished(), "missing result");
    check(host.getState().outcome == (fight ? battle::BattleOutcome::Victory :
                                            battle::BattleOutcome::Defeat), "wrong result");
    check(pair.host.returnToLobby(), "return to lobby");
    waitFor(pump, [&] { return pair.guest.state().phase == Phase::Lobby; }, "return not delivered");
    check(guest.isFinished() && !pair.guest.state().players[1].ready, "result lost on return");
}

void testDisconnect(bool hostLeaves) {
    Pair p;
    p.start("silent", "ironclad");
    int interrupted = 0;
    LanBattleSession remaining(hostLeaves ? p.b : p.a, [&](const auto& s) {
        check(!s.empty(), "missing interruption message");
        ++interrupted;
    });
    (hostLeaves ? p.host : p.guest).leave();
    waitFor([&] { remaining.poll(0); }, [&] { return interrupted; }, "disconnect detection");
    remaining.poll(0);
    check(interrupted == 1, "duplicate interruption");
    check(hostLeaves ? p.guest.state().phase == Phase::Offline :
                       p.host.state().phase == Phase::Waiting, "disconnect recovery");
}

}  // namespace

int main() {
    try {
        testRoom();
        Pair pair;
        pair.start("ironclad", "silent");
        match(pair, true);
        pair.start("silent", "silent");
        match(pair, false);
        testDisconnect(false);
        testDisconnect(true);
        std::cout << "PASS LAN room, V2 victory, defeat, rematch, privacy and disconnects\n";
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
