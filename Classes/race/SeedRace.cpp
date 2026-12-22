#include "race/SeedRace.h"

#include <algorithm>
#include <sstream>

namespace race {
namespace {
using adventure::NodeKind;
using lan::Phase;

lan::Config config(const content::GameplayData& data) {
    lan::Config cfg{"spirebound-race-2", {}};
    for (const auto& hero : data.characters()) cfg.characters.push_back(hero.id);
    return cfg;
}

bool decode(const std::string& text, Board& result) {
    std::istringstream in(text);
    Board next;
    if (!(in >> next.seed) || !next.seed) return false;
    for (auto& p : next.players) {
        if (!(in >> p.node >> p.floor >> p.hp >> p.maxHp >> p.normal >> p.elite
                 >> p.stops >> p.flawless >> p.quick >> p.shortcut >> p.victory >> p.done))
            return false;
        if (p.floor < 1 || p.floor > adventure::AdventureRun::kLayerCount ||
            p.maxHp <= 0 || p.maxHp > 10000 || p.hp < 0 || p.hp > p.maxHp ||
            (p.victory && (!p.done || !p.hp)) || (p.shortcut && !p.victory)) return false;
        for (int count : {p.normal, p.elite, p.stops, p.flawless, p.quick})
            if (count < 0 || count > adventure::AdventureRun::kLayerCount) return false;
    }
    if (!in.eof()) return false;
    result = next;
    return true;
}
}  // namespace

int Progress::routePoints() const {
    // The lift skips four floors. Credit the risk only after beating the boss.
    return normal * 40 + elite * 60 + stops * 30 + (shortcut ? 190 : 0);
}

int Progress::skillPoints() const { return flawless * 12 + quick * 8; }

int Progress::healthPoints() const {
    return victory && maxHp > 0 ? (80 * hp + maxHp / 2) / maxHp : 0;
}

int Progress::total() const {
    return routePoints() + skillPoints() + healthPoints() + (victory ? 500 : 0);
}

bool tookDamage(const std::vector<battle::BattleEvent>& log, battle::EntityId player) {
    for (const auto& e : log) {
        if (const auto* hit = std::get_if<battle::DamageDealt>(&e.data)) {
            if (hit->targetId == player && hit->hpLost > 0) return true;
        } else if (const auto* loss = std::get_if<battle::HpLost>(&e.data)) {
            if (loss->targetId == player && loss->amount > 0) return true;
        }
    }
    return false;
}

Referee::Referee(std::shared_ptr<const content::GameplayData> data) : map_(std::move(data)) {}

std::string Referee::start(const std::array<lan::Player, 2>& players) {
    return startWithSeed(players, adventure::AdventureRun::generateRandomSeed());
}

std::string Referee::startWithSeed(const std::array<lan::Player, 2>& players, std::uint32_t seed) {
    if (players[0].character != players[1].character) return "same_hero_required";
    const auto* hero = map_.data()->findCharacter(players[0].character);
    if (!hero || !seed || !map_.startNewRun(hero->id, seed)) return "invalid_config";
    board_ = {};
    board_.seed = seed;
    for (auto& p : board_.players) p.hp = p.maxHp = hero->maxHp;
    fighting_.fill(-1);
    return {};
}

std::string Referee::act(lan::Seat seat, const std::string& message) {
    const int i = seat == lan::Seat::Host ? 0 : 1;
    auto& p = board_.players[i];
    auto& fighting = fighting_[i];
    std::istringstream in(message);
    std::string kind;
    int id, hp;
    if (p.done || message.size() > 96 || !(in >> kind >> id >> hp) ||
        hp < 0 || hp > p.maxHp) return "bad_progress";
    const auto* target = map_.findNode(id);
    if (!target) return "bad_node";
    if (kind == "enter" || kind == "visit") {
        if (fighting >= 0 || !in.eof() || !hp || target->isBattle() != (kind == "enter"))
            return "bad_progress";
        const auto* from = map_.findNode(p.node);
        const bool reachable = from
            ? std::find(from->nextNodeIds.begin(), from->nextNodeIds.end(), id) != from->nextNodeIds.end()
            : target->layer == 0;
        if (!reachable) return "bad_route";
        if (kind == "enter") {
            if (hp != p.hp) return "bad_hp";
            fighting = id;
        } else {
            ++p.stops;
            p.node = id;
        }
        p.floor = target->layer + 1;
    } else if (kind == "hp") {
        if (fighting != id || !in.eof()) return "bad_progress";
    } else if (kind == "end") {
        int rounds;
        bool hurt;
        if (fighting != id || !(in >> rounds >> hurt) || rounds < 1 || !in.eof())
            return "bad_progress";
        fighting = -1;
        const bool boss = target->kind == NodeKind::BossBattle;
        const bool elite = target->kind == NodeKind::EliteBattle;
        p.done = boss || hp == 0;
        if (hp > 0) {
            if (boss) {
                p.victory = true;
                const auto* prev = map_.findNode(p.node);
                p.shortcut = prev && target->layer > prev->layer + 1;
            } else if (elite) {
                ++p.elite;
            } else {
                ++p.normal;
            }
            if (!hurt) ++p.flawless;
            if (rounds <= (boss ? 8 : elite ? 5 : 3)) ++p.quick;
            p.node = id;
        }
    } else {
        return "bad_progress";
    }
    p.hp = hp;
    return {};
}

std::string Referee::viewFor(lan::Seat) const {
    std::ostringstream out;
    out << board_.seed;
    for (const auto& p : board_.players)
        out << ' ' << p.node << ' ' << p.floor << ' ' << p.hp << ' ' << p.maxHp
            << ' ' << p.normal << ' ' << p.elite << ' ' << p.stops << ' ' << p.flawless
            << ' ' << p.quick << ' ' << p.shortcut << ' ' << p.victory << ' ' << p.done;
    return out.str();
}

Room::Room() : data(std::make_shared<content::GameplayData>()),
               referee_(data), network(config(*data)) {}

bool Room::host(std::uint16_t listenPort) { return network.host(listenPort, referee_); }

std::shared_ptr<adventure::AdventureRun> Room::begin() {
    const auto& state = network.state();
    if (state.phase != Phase::Playing || state.players[0].character != state.players[1].character ||
        !refresh()) return nullptr;
    seat_ = network.isHost() ? 0 : 1;
    auto run = std::make_shared<adventure::AdventureRun>(data);
    if (!run->startNewRun(state.players[0].character, board_.seed) ||
        run->maxHp() != me().maxHp) return nullptr;
    return run;
}

bool Room::refresh() {
    const auto& s = network.state();
    if (s.phase != Phase::Playing && s.phase != Phase::Finished) return false;
    if (s.revision == revision_) return true;
    Board next;
    if (!decode(s.battleView, next) || (board_.seed && next.seed != board_.seed) ||
        next.finished() != (s.phase == Phase::Finished)) return false;
    board_ = next;
    revision_ = s.revision;
    return true;
}

void Room::poll() {
    if (solo_) return;
    network.poll();
    // Once both scores are confirmed, leaving the results cannot undo a match.
    if (!board_.finished() && (!network.takeNotice().empty() || !refresh())) leave();
}

void Room::leave() {
    solo_ = true;
    network.leave();
}

void Room::send(const std::string& message) {
    if (solo_ || board_.finished()) return;
    if (!network.act(message)) {
        leave();
        return;
    }
    // Flush the host's final snapshot before showing a dismissible result.
    poll();
}

void Room::enterFight(int node, int hp) {
    fighting_ = node;
    lastHp_ = hp;
    send("enter " + std::to_string(node) + " " + std::to_string(hp));
}

void Room::updateHp(int hp) {
    if (fighting_ < 0 || hp == lastHp_) return;
    lastHp_ = hp;
    send("hp " + std::to_string(fighting_) + " " + std::to_string(hp));
}

void Room::finishFight(const battle::BattleState& state, const std::vector<battle::BattleEvent>& log) {
    if (fighting_ < 0 || state.players.empty() || state.outcome == battle::BattleOutcome::Undecided)
        return;
    const auto& hero = state.players.front().unit;
    const int hp = state.outcome == battle::BattleOutcome::Victory ? hero.hp : 0;
    send("end " + std::to_string(fighting_) + " " + std::to_string(hp) + " " +
         std::to_string(state.round) + " " + (tookDamage(log, hero.id) ? "1" : "0"));
    fighting_ = -1;
}

void Room::visit(int node, int hp) {
    send("visit " + std::to_string(node) + " " + std::to_string(hp));
}

}  // namespace race
