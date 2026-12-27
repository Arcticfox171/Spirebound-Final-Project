#include "race/SeedRace.h"
#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace race;
using adventure::AdventureRun;
using lan::Phase;
using namespace std::chrono_literals;

void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

template<class Step, class Ready>
void waitFor(Step step, Ready ready) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!ready()) {
        check(std::chrono::steady_clock::now() < deadline, "LAN timeout");
        step();
        std::this_thread::sleep_for(1ms);
    }
}

struct Pair {
    Room a, b;
    std::shared_ptr<AdventureRun> left, right;
    Pair() {
        check(a.host(0) && b.network.join("127.0.0.1", a.network.port()), "connect");
        auto sync = [&] { a.network.poll(); b.network.poll(); };
        waitFor(sync, [&] { return b.network.state().phase == Phase::Lobby; });
        check(a.network.selectCharacter("ironclad") && b.network.selectCharacter("silent") &&
              a.network.setReady(true) && b.network.setReady(true), "choose");
        waitFor(sync, [&] { return a.network.state().players[1].ready; });
        check(!a.network.startBattle() && a.network.takeNotice() == "same_hero_required",
              "must enforce same hero on host");
        check(b.network.selectCharacter("ironclad") && b.network.setReady(true), "reselect");
        waitFor(sync, [&] { return a.network.state().players[1].character == "ironclad" &&
                                   a.network.state().players[1].ready; });
        check(a.network.startBattle(), "race start");
        waitFor(sync, [&] { return b.network.state().phase == Phase::Playing; });
        left = a.begin();
        right = b.begin();
        check(left && right && a.board().seed == b.board().seed && a.board().seed,
              "seed mismatch");
        check(left->deck() == right->deck() && left->relics() == right->relics(), "loadout");
    }

    template<class Ready>
    void until(Ready ready) {
        waitFor([&] { a.poll(); b.poll(); check(!a.solo() && !b.solo(), "unexpected fallback"); },
                ready);
    }
};

battle::BattleState result(int hp, int rounds = 3) {
    battle::BattleState s;
    s.players.emplace_back();
    s.players[0].unit.id = 1;
    s.players[0].unit.hp = hp;
    s.round = rounds;
    s.outcome = hp ? battle::BattleOutcome::Victory : battle::BattleOutcome::Defeat;
    return s;
}

void testIndependentProgress() {
    Pair pair;
    auto& a = pair.a;
    auto& b = pair.b;
    a.enterFight(1, 80);
    b.enterFight(0, 80);
    a.updateHp(70);
    b.updateHp(42);
    pair.until([&] { return b.peer().hp == 70 && a.peer().hp == 42; });
    a.finishFight(result(76), {});
    b.finishFight(result(0), {});
    pair.until([&] { return a.peer().done && b.peer().total() == 60; });
    check(!a.board().finished() && b.me().total() == 0, "first death must wait");
    const int boss = pair.left->mapNodes().back().id;
    a.enterFight(boss, 76);
    pair.until([&] { return b.peer().floor == 6; });
    check(a.me().total() == 60, "lift cannot earn points before victory");
    a.finishFight(result(40, 8), {});
    pair.until([&] { return b.board().finished() && a.board().finished(); });
    check(a.me().total() == 810 && a.me().shortcut && b.peer().total() == a.me().total(),
          "shortcut or final HP bonus");
    b.leave();
    for (int i = 0; i < 10; ++i) a.poll();
    check(!a.solo() && a.board().finished(), "settlement must stay locked");
}

void testRealBattleAndTie() {
    Pair pair;
    auto play = [](Room& room, AdventureRun& run) {
        room.enterFight(0, run.currentHp());
        ui::LocalBattleSession fight(run.data(), *run.buildBattleConfig(0));
        check(fight.startupStatus().succeeded(), "battle init");
        for (int i = 0; !fight.isFinished() && i < 50; ++i) {
            check(fight.submitCommand({1, battle::EndTurn{}}).succeeded(), "end turn");
            room.updateHp(fight.getState().players.front().unit.hp);
        }
        check(run.completeBattle(0, fight.getState()) == adventure::PostBattleRoute::DefeatResult,
              "real defeat");
        room.finishFight(fight.getState(), fight.getLog());
        return fight.getState().round;
    };
    const auto rounds = play(pair.a, *pair.left);
    check(rounds == play(pair.b, *pair.right), "same decisions should be reproducible");
    pair.until([&] { return pair.a.board().finished() && pair.b.board().finished(); });
    check(pair.a.me().total() == pair.a.peer().total() && !pair.b.me().victory, "draw");
}

void testDisconnect() {
    for (bool hostLeaves : {false, true}) {
        for (bool waiting : {false, true}) {
            Pair pair;
            auto& survivor = hostLeaves ? pair.b : pair.a;
            auto& run = hostLeaves ? *pair.right : *pair.left;
            survivor.enterFight(1, 80);
            const auto s = result(waiting ? 0 : 61);
            run.completeBattle(1, s);
            survivor.finishFight(s, {});
            pair.until([&] { return survivor.me().hp == (waiting ? 0 : 61); });
            (hostLeaves ? pair.a : pair.b).leave();
            waitFor([&] { survivor.poll(); }, [&] { return survivor.solo(); });
            check(survivor.network.state().phase == Phase::Offline, "room not released");
            const int boss = run.mapNodes().back().id;
            check(waiting ? run.isFinished() && !run.isVictory() :
                            run.currentHp() == 61 && run.canEnterNode(boss), "lost solo progress");
            if (!waiting) {
                check(run.completeBattle(boss, result(12)) == adventure::PostBattleRoute::VictoryResult,
                      "solo completion");
                check(run.isVictory() && !survivor.board().finished(), "false race result");
            }
        }
    }
}

void testRules() {
    auto data = std::make_shared<content::GameplayData>();
    Referee ref(data);
    check(ref.start({{{"ironclad", true}, {"ironclad", true}}}).empty(), "ref start");
    auto act = [&](const std::string& command) { return ref.act(lan::Seat::Host, command).empty(); };
    check(!act("enter 4 80") && !act("visit 1 80") && !act("end 4 80 1 0") &&
          !act("hp 0 40") && !act("enter 0 99") && !act("enter 0 80 trailing"), "invalid input");
    check(act("enter 1 80") && !act("enter 0 80") && !act("hp 0 80") &&
          !act("end 1 90 1 0") && !act("end 1 30 0 0") && act("end 1 70 4 1"), "fight validation");
    check(!act("end 1 70 4 1") && !act("enter 1 70") && !act("visit 0 70") &&
          !act("enter 9 70"), "duplicate or illegal route");
    battle::BattleEvent e;
    e.data = battle::DamageDealt{1, 10, 10, 0};
    check(!tookDamage({e}, 1), "blocked damage");
    e.data = battle::DamageDealt{1, 10, 6, 4};
    battle::BattleEvent heal;
    heal.data = battle::HpHealed{1, 6};
    check(tookDamage({e, heal}, 1) && !tookDamage({e}, 2), "healing masked damage");
    e.data = battle::HpLost{1, 2, battle::HpLossCause::Poison};
    check(tookDamage({e}, 1), "poison");
    Progress hp;
    hp.hp = 35; hp.maxHp = 70; hp.victory = true;
    check(hp.healthPoints() == 40, "normalize HP");
    static_assert(Room::port == 39527, "race and coop share default TCP port 39527");
    static_assert(Room::alternatePort == 39528, "F2 switches to the alternate race port");
    Room host;
    check(host.host(0), "host race room");
    lan::Session wrongMode({"spirebound-coop-5", {"ironclad", "silent"}, "guest-key"});
    check(wrongMode.join("127.0.0.1", host.network.port()), "cross-mode connect");
    waitFor([&] { host.network.poll(); wrongMode.poll(); },
            [&] { return wrongMode.state().phase == Phase::Offline; });
    check(wrongMode.takeNotice() == "version_mismatch", "cross-mode must be rejected");
    check(host.network.state().phase == Phase::Waiting, "host stays waiting after wrong-mode reject");
    Room guest;
    check(guest.network.join("127.0.0.1", host.network.port()), "retry with race mode");
    waitFor([&] { host.network.poll(); guest.network.poll(); },
            [&] { return guest.network.state().phase == Phase::Lobby; });
}

using Kind = adventure::NodeKind;

template<class Visit>
void visitPaths(const AdventureRun& map, Visit visit) {
    std::vector<int> path;
    auto walk = [&](auto&& self, int id) -> void {
        path.push_back(id);
        const auto& next = map.findNode(id)->nextNodeIds;
        if (next.empty()) visit(path);
        for (int child : next) self(self, child);
        path.pop_back();
    };
    for (const auto& n : map.mapNodes()) if (!n.layer) walk(walk, n.id);
}

void testScoring() {
    Pair pair;
    std::vector<int> route;
    const auto& map = *pair.left;
    visitPaths(map, [&](const auto& path) {
        for (int node : path)
            if (map.findNode(node)->kind == Kind::EliteBattle) route = path;
    });
    check(route.size() == AdventureRun::kLayerCount, "missing elite route");
    int battles = 0;
    int routePoints = 0;
    for (int id : route) {
        const auto& node = *map.findNode(id);
        if (!node.isBattle()) {
            pair.a.visit(id, 80);
            pair.b.visit(id, 80);
            routePoints += 30;
            continue;
        }
        ++battles;
        const bool elite = node.kind == Kind::EliteBattle;
        const bool boss = node.kind == Kind::BossBattle;
        if (!boss) routePoints += elite ? 60 : 40;
        for (auto* room : {&pair.a, &pair.b}) {
            room->enterFight(id, 80);
            const int limit = boss ? 8 : elite ? 5 : 3;
            battle::BattleEvent hit;
            hit.data = battle::DamageDealt{1, 20, 0, 20};
            room->finishFight(result(boss ? 60 : 80, limit + (room == &pair.b)),
                              boss ? std::vector{hit} : std::vector<battle::BattleEvent>{});
        }
    }
    pair.until([&] { return pair.a.board().finished() && pair.b.board().finished(); });
    const auto& a = pair.a.me();
    const int slow = routePoints + 12 * (battles - 1) + 60 + 500;
    check(a.routePoints() == routePoints && a.flawless == battles - 1 && a.quick == battles &&
          a.healthPoints() == 60 && a.total() == slow + 8 * battles, "full-route points");
    check(pair.b.me().quick == 0 && pair.b.me().total() == slow, "speed cutoffs");
}

void testRoutes() {
    auto data = std::make_shared<content::GameplayData>();
    AdventureRun map(data);
    int routes = 0, low = 1000, high = 0;
    for (unsigned seed = 1; seed <= 128; ++seed) {
        Referee initial(data);
        check(initial.startWithSeed({{{"ironclad", true}, {"ironclad", true}}}, seed).empty() &&
              map.startNewRun("ironclad", seed), "seeded map");
        visitPaths(map, [&](const auto& path) {
            auto ref = initial;
            int expected = 580;
            for (int id : path) {
                const auto& node = *map.findNode(id);
                const auto step = std::to_string(id) + " 80";
                if (node.isBattle()) {
                    check(ref.act(lan::Seat::Host, "enter " + step).empty() &&
                          ref.act(lan::Seat::Host, "end " + step + " 3 0").empty(), "legal fight");
                    expected += 20;
                    if (node.kind != Kind::BossBattle) expected += node.kind == Kind::EliteBattle ? 60 : 40;
                } else {
                    check(ref.act(lan::Seat::Host, "visit " + step).empty(), "legal stop");
                    check(!ref.act(lan::Seat::Host, "visit " + step).empty(), "duplicate stop");
                    expected += 30;
                }
            }
            const auto& p = ref.board().players[0];
            if (path.size() == 2) expected += 190;
            check(p.victory && p.shortcut == (path.size() == 2) && p.total() == expected, "route score");
            low = std::min(low, p.total());
            high = std::max(high, p.total());
            ++routes;
        });
    }
    check(routes > 128 && low >= 840 && high <= 920, "route bounds");
    std::cout << "Perfect routes: " << routes << ", range " << low << " - " << high << '\n';
}

void testRolls() {
    auto data = std::make_shared<content::GameplayData>();
    for (const auto& hero : data->characters()) {
        for (unsigned seed = 1; seed <= 64; ++seed) {
            AdventureRun a(data), b(data);
            check(a.startNewRun(hero.id, seed) && b.startNewRun(hero.id, seed), "start");
            (void)a.generateRewardOffer(0);
            for (const auto& n : a.mapNodes()) {
                const int node = n.id;
                const auto l = a.generateRewardOffer(node), r = b.generateRewardOffer(node);
                check(l.cardChoices == r.cardChoices && l.relicReward == r.relicReward,
                      "reward mismatch");
                check(n.kind == b.findNode(node)->kind && n.nextNodeIds == b.findNode(node)->nextNodeIds &&
                      n.enemyIds == b.findNode(node)->enemyIds, "seeded map mismatch");
            }
            const auto lc = a.buildBattleConfig(1), rc = b.buildBattleConfig(1);
            ui::LocalBattleSession l(data, *lc), r(data, *rc);
            const auto& lh = l.getState().players.at(0).hand;
            const auto& rh = r.getState().players.at(0).hand;
            check(lh.size() == rh.size(), "opening hand size");
            for (size_t i = 0; i < lh.size(); ++i)
                check(lh[i].definitionId == rh[i].definitionId, "opening draw");
            int entry = -1, event = -1;
            for (const auto& n : a.mapNodes()) if (n.layer == 0) {
                for (int next : n.nextNodeIds) if (a.findNode(next)->kind == Kind::Event) {
                    entry = n.id;
                    event = next;
                }
            }
            check(entry >= 0, "event unreachable");
            a.completeBattle(entry, result(60));
            b.completeBattle(entry, result(60));
            const auto x = a.eventOffer(event), y = b.eventOffer(event);
            check(x && y && x->kind == y->kind && x->rewardId == y->rewardId, "event mismatch");
        }
    }
}
}  // namespace

int main() {
    try {
        testRules();
        testRolls();
        testIndependentProgress();
        testScoring();
        testRealBattleAndTie();
        testDisconnect();
        testRoutes();
        std::cout << "Seed race passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
