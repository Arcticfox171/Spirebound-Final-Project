#include "Voyage.h"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace fog {
const Card cards[Count] = {
    {"回钩", "造成 6 点伤害", 1, 6, 0, 0},
    {"缆盾", "获得 7 点护盾", 1, 0, 7, 0},
    {"墨潮", "施加 4 层中毒", 1, 0, 0, 4},
    {"破浪", "造成 15 点伤害", 2, 15, 0, 0},
    {"雾衣", "护盾 +5  ·  毒 +2", 1, 0, 5, 2},
    {"飞火", "造成 4 点伤害", 0, 4, 0, 0},
    {"深海花", "伤害 10  ·  毒 +6", 2, 10, 0, 6},
    {"礁甲", "护盾 +11  ·  伤害 7", 1, 7, 11, 0},
    {"雷引", "造成 13 点伤害", 1, 13, 0, 0}
};
const char* const enemies[3] = {"锈潮蟹", "浮光鳐", "沉钟之主"};

bool View::over() const {
    return won() || party[0].hp == 0 || (count == 2 && party[1].hp == 0);
}

string View::encode() const {
    std::ostringstream out;
    out << count << ' ' << active << ' ' << round << ' ' << enemy << ' ' << hp
        << ' ' << maximum << ' ' << shield << ' ' << poison << ' ' << attack << ' ' << defend;
    for (int i = 0; i < count; ++i) {
        const auto& p = party[i];
        out << ' ' << p.hp << ' ' << p.shield << ' ' << p.energy << ' ' << p.draw << ' ' << p.discard;
    }
    out << ' ' << hand.size();
    for (auto c : hand) out << ' ' << c.id << ' ' << c.kind;
    out << ' ' << log.size();
    for (const auto& line : log) out << ' ' << std::quoted(line);
    return out.str();
}

bool View::decode(const string& data, View& result) {
    View v;
    std::istringstream in(data);
    if (!(in >> v.count >> v.active >> v.round >> v.enemy >> v.hp >> v.maximum
             >> v.shield >> v.poison >> v.attack >> v.defend)) return false;
    if (v.count != 2 || v.active < 0 || v.active >= v.count || v.enemy < 0 || v.enemy > 2 ||
        v.maximum <= 0 || v.maximum > 1000 || v.hp < 0 || v.hp > v.maximum) return false;
    for (auto& p : v.party) {
        if (!(in >> p.hp >> p.shield >> p.energy >> p.draw >> p.discard) ||
            p.hp < 0 || p.hp > 42 || p.energy < 0 || p.energy > 3) return false;
    }
    int amount;
    if (!(in >> amount) || amount < 0 || amount > 5) return false;
    v.hand.resize(amount);
    for (auto& c : v.hand)
        if (!(in >> c.id >> c.kind) || c.kind < 0 || c.kind >= Count) return false;
    if (!(in >> amount) || amount < 0 || amount > 40) return false;
    v.log.resize(amount);
    for (auto& line : v.log)
        if (!(in >> std::quoted(line)) || line.size() > 250) return false;
    if (!(in >> std::ws).eof()) return false;
    result = std::move(v);
    return true;
}

void Voyage::log(const string& line) {
    if (state_.log.size() == 40) state_.log.erase(state_.log.begin());
    state_.log.push_back(line);
}

void Voyage::draw(int seat) {
    auto& pile = piles_[seat];
    while (pile.hand.size() < 5) {
        if (pile.draw.empty()) {
            if (pile.discard.empty()) break;
            pile.draw.swap(pile.discard);
            std::shuffle(pile.draw.begin(), pile.draw.end(), random_);
            log("P" + to_string(seat + 1) + "  弃牌洗回抽牌堆");
        }
        pile.hand.push_back(pile.draw.back());
        pile.draw.pop_back();
    }
}

void Voyage::intent() {
    auto& s = state_;
    const bool hurt = s.hp * 2 <= s.maximum;
    if (s.enemy == 0) {
        s.attack = s.round % 2 ? 7 : 4;
        s.defend = s.round % 2 ? 0 : 7;
    } else if (s.enemy == 1) {
        s.attack = hurt ? 12 : 8;
        s.defend = 0;
    } else {
        s.attack = (s.round % 3 == 0 ? 14 : 8) + (hurt ? 4 : 0);
        s.defend = s.round % 3 == 2 ? 8 : 0;
    }
}

void Voyage::setup(int count, int enemy, int hp, int bonus) {
    state_ = View{};
    auto& s = state_;
    s.count = count;
    s.enemy = enemy;
    const int health[] = {38, 44, 78};
    s.maximum = s.hp = count == 2 ? 148 : health[enemy];
    for (int i = 0; i < count; ++i) {
        s.party[i].hp = hp;
        s.party[i].shield = 5;
        auto& pile = piles_[i];
        pile = Piles{};
        int id = 100 * (i + 1);
        for (int kind : {Hook, Hook, Hook, Brace, Brace, Ink, Ink, Spear, Veil, Flare})
            pile.draw.push_back({++id, kind});
        std::shuffle(pile.draw.begin(), pile.draw.end(), random_);
        if (bonus >= 0) pile.draw.push_back({++id, bonus});
        draw(i);
    }
    intent();
    log("潮汐扣  ·  开战时每人获得 5 点护盾");
    log("第 1 回合  ·  P1 先行");
}

void Voyage::solo(int enemy) { setup(1, enemy, 42, -1); }

bool Voyage::reward(int kind) {
    if (state_.count != 1 || !state_.won() || state_.enemy == 2 ||
        kind < Bloom || kind >= Count) return false;
    setup(1, 2, std::min(42, state_.party[0].hp + 8), kind);
    log(string("新卡入手  ·  ") + cards[kind].name);
    return true;
}

string Voyage::start(const std::array<lan::Player, 2>& players) {
    for (const auto& player : players)
        if (player.character != "keeper") return "unknown_character";
    setup(2, 2, 42, -1);
    return {};
}

static int hit(int& hp, int& shield, int damage) {
    const int blocked = std::min(shield, damage);
    shield -= blocked;
    const int loss = std::min(hp, damage - blocked);
    hp -= loss;
    return loss;
}

void Voyage::play(int seat, const Card& card) {
    auto& s = state_;
    auto& p = s.party[seat];
    p.energy -= card.cost;
    string entry = "P" + to_string(seat + 1) + "  " + card.name;
    if (card.damage) {
        const int bonus = s.poison > 0 ? 2 : 0;
        int loss = hit(s.hp, s.shield, card.damage + bonus);
        entry += "  敌生命 -" + to_string(loss);
        if (bonus) entry += "（追光 +2）";
    }
    if (card.guard) {
        p.shield += card.guard;
        entry += "  护盾 +" + to_string(card.guard);
    }
    log(entry);
    if (card.poison && s.hp) {
        s.poison += card.poison + 1;
        log("墨晶瓶  ·  中毒 +" + to_string(card.poison) + "，额外 +1");
    }
    intent();
}

void Voyage::end() {
    auto& s = state_;
    auto& pile = piles_[s.active];
    auto& current = s.party[s.active];
    pile.discard.insert(pile.discard.end(), pile.hand.begin(), pile.hand.end());
    pile.hand.clear();
    if (current.energy > 0) {
        current.shield += current.energy * 2;
        log("P" + to_string(s.active + 1) + "  潮汐扣  ·  护盾 +" + to_string(current.energy * 2));
    }
    current.energy = 0;
    if (s.active + 1 < s.count) {
        ++s.active;
        log("P2 开始行动");
        return;
    }
    // Poison can kill the enemy. A survivor commits to the intent the UI showed.
    if (s.poison) {
        const int loss = std::min(s.hp, s.poison);
        s.hp -= loss;
        --s.poison;
        log("毒发  ·  敌生命 -" + to_string(loss) + "，中毒衰减 1 层");
        if (s.won()) return;
    }
    s.shield = s.defend;
    if (s.defend) log("敌方获得 " + to_string(s.defend) + " 点护盾");
    for (int i = 0; i < s.count; ++i) {
        auto& p = s.party[i];
        int loss = hit(p.hp, p.shield, s.attack);
        log("敌方攻击 " + to_string(s.attack) + "  ·  P" + to_string(i + 1) + " 生命 -" + to_string(loss));
        p.shield = 0;
    }
    if (s.over()) return;
    ++s.round;
    s.active = 0;
    log("第 " + to_string(s.round) + " 回合  ·  能量恢复");
    for (int i = 0; i < s.count; ++i) {
        s.party[i].energy = 3;
        draw(i);
    }
    intent();
}

string Voyage::act(lan::Seat actor, const string& command) {
    if (finished()) return "already_finished";
    const int seat = actor == lan::Seat::Host ? 0 : 1;
    if (seat != state_.active) return "not_your_turn";
    if (command == "end") {
        end();
    } else {
        int id;
        string verb, target, extra;
        std::istringstream input(command);
        if (!(input >> verb >> id >> target) || verb != "play" || (input >> extra))
            return "bad_action";
        auto& pile = piles_[seat];
        const auto it = std::find_if(pile.hand.begin(), pile.hand.end(),
                                     [id](Copy c) { return c.id == id; });
        if (it == pile.hand.end()) return "not_your_card";
        const auto& card = cards[it->kind];
        if (target != (card.damage || card.poison ? "enemy" : "self")) return "bad_target";
        if (card.cost > state_.party[seat].energy) return "low_energy";
        pile.discard.push_back(*it);
        pile.hand.erase(it);
        play(seat, card);
    }
    if (finished()) log(state_.won() ? "战斗胜利" : "航行失败");
    return {};
}

View Voyage::view(int viewer) const {
    View result = state_;
    for (int i = 0; i < result.count; ++i) {
        result.party[i].draw = static_cast<int>(piles_[i].draw.size());
        result.party[i].discard = static_cast<int>(piles_[i].discard.size());
    }
    result.hand = piles_[viewer].hand;
    return result;
}

string Voyage::viewFor(lan::Seat seat) const {
    return view(seat == lan::Seat::Host ? 0 : 1).encode();
}
} // namespace fog
