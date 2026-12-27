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
    static_assert(CoopRoom::port == 39527, "coop default TCP port");
    Pair pair;
    lan::Session extra({"spirebound-coop-5", {"ironclad", "silent"}});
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

void testReport() {
    std::vector<battle::BattleEvent> events;
    auto add = [&](battle::EntityId id, battle::BattleEventData data) {
        battle::BattleEvent event;
        if (id) event.sourceId = id;
        event.data = std::move(data);
        events.push_back(std::move(event));
    };
    add(1, battle::CardPlayed{1, {}});
    add(1, battle::DamageDealt{3, 15, 4, 7});
    add(2, battle::DamageDealt{3, 4, 4, 0});
    add(2, battle::BlockGained{2, 9});
    add(3, battle::BlockGained{3, 30});
    add(3, battle::DamageDealt{2, 11, 9, 2});
    add(0, battle::HpLost{3, 5, battle::HpLossCause::Poison});
    add(0, battle::HpLost{2, 3, battle::HpLossCause::Poison});
    add(2, battle::HpHealed{2, 4});
    const auto s = ui::summarizeCoop(events);
    check(s.roles[0].damage == 7 && s.roles[1].damage == 0 && s.poison == 5, "damage breakdown");
    check(s.roles[0].cards == 1 && s.roles[1].cards == 0 && s.roles[1].block == 9 &&
          s.roles[1].lost == 5 && s.roles[1].healed == 4, "defense breakdown");
}

void verifyReport(const LanBattleSession& session) {
    const auto stats = session.report();
    const auto& state = session.getState();
    const auto& boss = state.enemies.front().unit;
    check(stats.roles[0].damage + stats.roles[1].damage + stats.poison ==
          static_cast<std::uint64_t>(boss.maxHp - boss.hp), "damage differs from boss HP");
    for (int i = 0; i < 2; ++i) {
        const auto& p = state.players[i].unit;
        if (p.id == session.withdrawn()) continue;
        check(stats.roles[i].lost + p.hp == stats.roles[i].healed + p.maxHp, "HP mismatch");
    }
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
    verifyReport(host);
    verifyReport(guest);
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
    waitFor([&] { remaining.poll(0); }, [&] {
        return interrupted || remaining.prompt() == ui::CoopPrompt::Disconnected;
    }, "disconnect detection");
    if (!hostLeaves) {
        check(!interrupted && remaining.detached(), "host lost engine");
        remaining.choose(ui::CoopChoice::Leave);
    }
    remaining.poll(0);
    check(interrupted == 1, "duplicate interruption");
    check(p.guest.state().phase == Phase::Offline && p.host.state().phase == Phase::Offline,
          "room still listening");
}

using ui::CoopChoice;
using ui::CoopPrompt;

void testContinue(bool offline, bool takeOver, bool hostActs, bool ended) {
    Pair p;
    p.start("ironclad", "silent");
    LanBattleSession host(p.a), guest(p.b);
    auto& leader = hostActs ? host : guest;
    auto& peer = hostActs ? guest : host;
    const auto me = leader.getLocalPlayerId();
    const auto other = peer.getLocalPlayerId();
    auto pump = [&] { host.poll(0); if (!offline || !host.detached()) guest.poll(0); };
    auto confirm = [&](auto done) { waitFor(pump, done, "missing synchronized choice"); };
    host.poll(65);
    guest.poll(65);
    check(!host.countdown() && host.prompt() == CoopPrompt::None &&
          guest.prompt() == CoopPrompt::None, "thinking is not idle");
    if (ended) {
        check(leader.submitCommand({me, battle::EndTurn{}}).succeeded(), "end before timeout");
        confirm([&] { return peer.getState().revision == 2 && leader.getState().revision == 2; });
    }
    const auto hand = peer.getState().players[other - 1].hand;
    const auto last = leader.getLog().size();
    if (offline) {
        p.guest.leave();
        confirm([&] { return host.prompt() == CoopPrompt::Disconnected; });
        check(!leader.submitCommand({me, battle::EndTurn{}}).succeeded(), "input behind modal");
    } else {
        check(!p.host.act("takeover"), "unauthorized early takeover");
        p.host.takeNotice();
        guest.poll(90);
        check(guest.prompt() == CoopPrompt::None && !guest.countdown(), "guest advanced clock");
        check(!p.guest.setCountdown(0), "guest set host timer");
        host.poll(45);
        confirm([&] { return guest.countdown() == 15; });
        check(leader.countdown() == 15 && peer.countdown() == 15, "idle warning");
        host.poll(15);
        confirm([&] { return p.guest.state().countdown == 0; });
        check(leader.prompt() == CoopPrompt::Idle && peer.prompt() == CoopPrompt::None,
              "wrong idle recipient");
        leader.choose(CoopChoice::Wait);
        confirm([&] { return p.host.state().countdown == -1 && p.guest.state().countdown == -1; });
        check(host.getLog().size() == last && guest.getLog().size() == last, "wait replayed log");
        check(leader.prompt() == CoopPrompt::None, "wait did not dismiss");
        host.poll(45);
        confirm([&] { return guest.countdown() == 15; });
        host.poll(15);
        confirm([&] { return p.guest.state().countdown == 0; });
    }
    leader.choose(takeOver ? CoopChoice::TakeOver : CoopChoice::Withdraw);
    confirm([&] { return (takeOver ? leader.takingOver() : leader.withdrawn() == other) &&
                         (offline || peer.observing()); });
    check(leader.prompt() == CoopPrompt::None, "prompt not closed");
    if (!offline) {
        check(!peer.submitCommand({other, battle::EndTurn{}}).succeeded(), "observer played");
        check(!p.host.act("takeover"), "double takeover");
        p.host.takeNotice();
    }
    if (takeOver) {
        check(leader.getLog().size() == last, "takeover replayed events");
        if (!ended) {
            check(leader.canSwitch(), "cannot switch");
            leader.switchCharacter();
            confirm([&] { return leader.getLocalPlayerId() == other; });
            check(leader.getLog().size() == last, "switch replayed events");
        }
        check(leader.getLocalPlayerId() == other, "wrong actor");
        const auto& got = leader.getState().players[other - 1].hand;
        check(got.size() == hand.size() && got.front().id == hand.front().id, "lost hand");
        const auto energy = leader.getState().players[other - 1].energy;
        const auto card = got.front();
        auto info = leader.findCardInfo(card.definitionId);
        battle::PlayCard play{card.id};
        if (info->type == battle::CardType::Attack) play.targetId = leader.getState().enemies[0].unit.id;
        const auto rev = leader.getState().revision;
        check(leader.submitCommand({other, play}).succeeded(), "play teammate card");
        confirm([&] { return leader.getState().revision == rev + 1; });
        check(leader.getState().players[other - 1].energy == energy - info->cost, "wrong energy");
    } else {
        const auto& state = leader.getState();
        check(state.players[other - 1].unit.hp == 0 && state.round == (ended ? 2u : 1u),
              "withdrawal blocked the round");
        const auto& intent = state.enemies[0].intent;
        check(!intent || intent->targetIds.empty() || intent->targetIds.front() == me,
              "retired player targeted");
    }
    for (int i = 0; i < 55 && !leader.isFinished(); ++i) {
        const auto actor = leader.getLocalPlayerId();
        const auto rev = leader.getState().revision;
        check(leader.submitCommand({actor, battle::EndTurn{}}).succeeded(), "stalled handoff");
        confirm([&] { return leader.getState().revision == rev + 1 &&
                             (offline || peer.getState().revision == rev + 1); });
    }
    check(leader.isFinished() && (offline || peer.isFinished()), "could not finish");
    verifyReport(leader);
    if (offline) {
        check(p.guest.join("127.0.0.1", p.host.port()), "late rejoin");
        waitFor([&] { host.poll(0); p.guest.poll(); },
                [&] { return p.guest.state().phase == Phase::Offline; }, "join after result");
        check(p.guest.takeNotice() == "not_playing" && host.isFinished(), "finished fight reopened");
        check(p.host.returnToLobby() && p.host.state().phase == Phase::Offline, "listener not closed");
    } else verifyReport(peer);
    if (!offline) {
        check(p.host.returnToLobby(), "return after idle");
        p.sync(Phase::Lobby);
        p.start("silent", "ironclad");
        LanBattleSession nextHost(p.a), nextGuest(p.b);
        for (auto* session : {&nextHost, &nextGuest}) {
            check(!session->takingOver() && !session->observing() && !session->withdrawn() &&
                  session->getState().revision == 1, "rematch retained control override");
        }
    }
}

void testRejoin(bool takeOver, bool crossRound) {
    Pair p;
    p.start("ironclad", "ironclad");
    LanBattleSession host(p.a), guest(p.b);
    const auto port = p.host.port();
    auto pump = [&] { host.poll(0); p.guest.poll(); };
    auto request = [&] {
        check(p.guest.join("127.0.0.1", port), "request rejoin");
        waitFor(pump, [&] { return host.prompt() == CoopPrompt::Rejoin &&
                                    p.guest.rejoinPending(); }, "approval prompt");
        check(!p.guest.act("2 end") && !host.submitCommand({1, battle::EndTurn{}}).succeeded(),
              "unauthorized action while pending");
        p.guest.takeNotice();
    };
    auto drop = [&] {
        p.guest.leave();
        waitFor([&] { host.poll(0); }, [&] { return host.prompt() == CoopPrompt::Disconnected; },
                "lost reserved seat");
        check(p.host.isHost() && p.host.port() == port && p.host.guestAbsent(), "listener closed");
    };
    auto playFirst = [](LanBattleSession& side) {
        const auto actor = side.getLocalPlayerId();
        const auto& s = side.getState();
        const auto& card = s.players[actor - 1].hand.front();
        battle::PlayCard play{card.id};
        if (side.findCardInfo(card.definitionId)->type == battle::CardType::Attack)
            play.targetId = s.enemies.front().unit.id;
        check(side.submitCommand({actor, play}).succeeded(), "card before return");
    };
    playFirst(guest);
    waitFor([&] { host.poll(0); guest.poll(0); }, [&] { return host.getState().revision == 2; },
            "guest card not received");
    const auto original = guest.getState().players[1];
    drop();
    host.choose(takeOver ? CoopChoice::TakeOver : CoopChoice::Withdraw);
    if (crossRound) {
        for (int i = 0; i < 4; ++i) {
            check(host.submitCommand({1, battle::EndTurn{}}).succeeded(), "solo end");
            if (takeOver) check(host.submitCommand({2, battle::EndTurn{}}).succeeded(), "other end");
        }
        check(host.getState().round == 5 && host.getLog().size() > 80, "longer history");
    }
    playFirst(host);
    if (takeOver) {
        host.switchCharacter();
        check(host.getLocalPlayerId() == 2, "takeover actor");
        playFirst(host);
    }
    const auto expected = takeOver ? host.getState().players[1] : original;
    const auto before = host.getState().revision;
    const auto enemyHp = host.getState().enemies[0].unit.hp;
    CoopRoom stranger;
    check(stranger.network.join("127.0.0.1", port), "third player join");
    waitFor([&] { host.poll(0); stranger.network.poll(); },
            [&] { return stranger.network.state().phase == Phase::Offline; }, "seat not protected");
    check(stranger.network.takeNotice() == "seat_reserved" && host.prompt() == CoopPrompt::None,
          "other device stole seat");
    request();
    p.guest.leave();
    waitFor(pump, [&] { return host.prompt() == CoopPrompt::None; }, "cancel request");
    host.choose(CoopChoice::Accept);
    check(host.detached(), "late approval");
    request();
    host.choose(CoopChoice::Decline);
    waitFor(pump, [&] { return p.guest.state().phase == Phase::Offline; }, "rejected guest");
    check(p.guest.takeNotice() == "rejoin_declined" && host.getState().revision == before &&
          host.detached() && host.takingOver() == takeOver, "decline mutated game");
    request();
    host.choose(CoopChoice::Accept);
    waitFor(pump, [&] { return p.guest.state().phase == Phase::Playing; }, "resume after rejection");
    LanBattleSession recovered(p.b);
    const auto& player = recovered.getState().players.at(1);
    check(host.rejoined() && recovered.rejoined() && !host.detached() && !host.withdrawn() &&
          !host.controller() && !host.canSwitch() && host.getLocalPlayerId() == 1 &&
          recovered.getLocalPlayerId() == 2, "control not returned");
    check(player.unit.hp == expected.unit.hp && player.energy == expected.energy &&
          player.hand.size() == expected.hand.size() && player.hand.front().id == expected.hand.front().id &&
          player.turnEnded == (!takeOver && crossRound), "guest resources changed");
    check(host.getState().players[1].hand.empty() && recovered.getState().players[0].hand.empty() &&
          !host.submitCommand({2, battle::EndTurn{}}).succeeded(), "hand privacy or control");
    check(host.getState().revision == recovered.getState().revision &&
          recovered.getState().enemies[0].unit.hp == enemyHp &&
          recovered.getLog().back().sequence == host.getLog().back().sequence &&
          recovered.getLog().size() <= 80, "bad recovery snapshot");
    verifyReport(recovered);
    check(recovered.report().roles[1].cards == host.report().roles[1].cards, "lost early cards");
    const auto round = host.getState().round;
    if (!player.turnEnded) check(recovered.submitCommand({2, battle::EndTurn{}}).succeeded(), "guest end");
    check(host.submitCommand({1, battle::EndTurn{}}).succeeded(), "host end");
    waitFor([&] { host.poll(0); recovered.poll(0); },
            [&] { return recovered.getState().round == round + 1 && host.getState().round == round + 1; },
            "cannot advance after reconnect");
    check(!recovered.getState().players[1].turnEnded && !recovered.getState().players[1].hand.empty(),
          "returned guest missed new hand");
    // A second failure can be resolved before choosing a fallback mode.
    drop();
    request();
    host.choose(CoopChoice::Accept);
    waitFor(pump, [&] { return p.guest.state().phase == Phase::Playing; }, "second reconnect");
    LanBattleSession again(p.b);
    check(again.getState().round == round + 1 && host.prompt() == CoopPrompt::None, "second return");
    playFirst(again);
    waitFor([&] { host.poll(0); again.poll(0); },
            [&] { return again.getState().revision == host.getState().revision &&
                         host.report().roles[1].cards == recovered.report().roles[1].cards + 1; },
            "guest cannot play after restart");
    verifyReport(again);
}

void testRejoinAfterEnd(bool takeOver) {
    Pair p;
    p.start("ironclad", "silent");
    LanBattleSession host(p.a), guest(p.b);
    check(guest.submitCommand({2, battle::EndTurn{}}).succeeded(), "end guest turn");
    waitFor([&] { host.poll(0); guest.poll(0); },
            [&] { return host.getState().players[1].turnEnded; }, "guest not ended");
    p.guest.leave();
    waitFor([&] { host.poll(0); }, [&] { return host.detached(); }, "drop after end");
    host.choose(takeOver ? CoopChoice::TakeOver : CoopChoice::Withdraw);
    check(p.guest.join("127.0.0.1", p.host.port()), "join after turn");
    auto pump = [&] { host.poll(0); p.guest.poll(); };
    waitFor(pump, [&] { return host.prompt() == CoopPrompt::Rejoin; }, "no approval");
    host.choose(CoopChoice::Accept);
    waitFor(pump, [&] { return p.guest.state().phase == Phase::Playing; }, "join after end");
    LanBattleSession again(p.b);
    check(again.getState().players.at(1).turnEnded && !host.canSwitch() &&
          host.getState().round == 1, "reconnect granted extra turn");
    host.poll(61);
    waitFor([&] { host.poll(0); again.poll(0); },
            [&] { return again.prompt() == CoopPrompt::Idle; }, "idle timer not restored");
    again.choose(CoopChoice::Withdraw);
    waitFor([&] { host.poll(0); again.poll(0); },
            [&] { return host.withdrawn() == 1; }, "guest could not withdraw host");
    p.guest.leave();
    waitFor([&] { host.poll(0); }, [&] { return host.detached(); }, "disconnect during idle");
    check(!host.observing() && !host.withdrawn() && host.getState().players[0].unit.hp > 0 &&
          host.submitCommand({host.getLocalPlayerId(), battle::EndTurn{}}).succeeded(),
          "observer host could not continue");
}

void testWakeUp() {
    Pair p;
    p.start("ironclad", "silent");
    LanBattleSession host(p.a), guest(p.b);
    check(host.submitCommand({1, battle::EndTurn{}}).succeeded(), "end turn");
    host.poll(60);
    check(host.prompt() == CoopPrompt::Idle, "missing idle modal");
    check(guest.submitCommand({2, battle::EndTurn{}}).succeeded(), "resume");
    waitFor([&] { host.poll(0); guest.poll(0); }, [&] { return host.getState().round == 2; },
            "late action");
    host.choose(CoopChoice::TakeOver);
    check(host.prompt() == CoopPrompt::None && !host.takingOver(), "stale choice accepted");
}

}  // namespace

int main() {
    try {
        testReport();
        testRoom();
        Pair pair;
        pair.start("ironclad", "silent");
        match(pair, true);
        pair.start("silent", "silent");
        match(pair, false);
        testDisconnect(false);
        testDisconnect(true);
        testWakeUp();
        for (bool takeOver : {false, true}) {
            testRejoinAfterEnd(takeOver);
            for (bool crossRound : {false, true}) testRejoin(takeOver, crossRound);
            for (bool ended : {false, true}) testContinue(true, takeOver, true, ended);
            for (bool hostActs : {false, true}) testContinue(false, takeOver, hostActs, true);
        }
        std::cout << "PASS LAN room, V2 victory, defeat, rematch, privacy and disconnects\n";
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
