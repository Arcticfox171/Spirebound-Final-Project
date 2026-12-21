#include "lan/BattleProtocol.h"

#include <cctype>
#include <cstdint>
#include <limits>
#include <map>
#include <sstream>
#include <utility>
#include <variant>

namespace lan {
namespace battle_wire {

const char* statusTypeName(StatusType type) noexcept {
    switch (type) {
        case StatusType::Strength: return "Strength";
        case StatusType::Dexterity: return "Dexterity";
        case StatusType::Vulnerable: return "Vulnerable";
        case StatusType::Weak: return "Weak";
        case StatusType::Metallicize: return "Metallicize";
        case StatusType::Barricade: return "Barricade";
        case StatusType::NoxiousFumes: return "NoxiousFumes";
    }
    return "";
}

bool parseStatusType(const std::string& name, StatusType& out) noexcept {
    if (name == "Strength") { out = StatusType::Strength; return true; }
    if (name == "Dexterity") { out = StatusType::Dexterity; return true; }
    if (name == "Vulnerable") { out = StatusType::Vulnerable; return true; }
    if (name == "Weak") { out = StatusType::Weak; return true; }
    if (name == "Metallicize") { out = StatusType::Metallicize; return true; }
    if (name == "Barricade") { out = StatusType::Barricade; return true; }
    if (name == "NoxiousFumes") { out = StatusType::NoxiousFumes; return true; }
    return false;
}

const char* eventKindName(EventKind kind) noexcept {
    switch (kind) {
        case EventKind::BattleStarted: return "BattleStarted";
        case EventKind::TurnStarted: return "TurnStarted";
        case EventKind::TurnEnded: return "TurnEnded";
        case EventKind::CardDrawn: return "CardDrawn";
        case EventKind::CardPlayed: return "CardPlayed";
        case EventKind::CardDiscarded: return "CardDiscarded";
        case EventKind::CardExhausted: return "CardExhausted";
        case EventKind::DeckShuffled: return "DeckShuffled";
        case EventKind::EnergyChanged: return "EnergyChanged";
        case EventKind::DamageDealt: return "DamageDealt";
        case EventKind::BlockGained: return "BlockGained";
        case EventKind::BlockLost: return "BlockLost";
        case EventKind::HpLost: return "HpLost";
        case EventKind::HpHealed: return "HpHealed";
        case EventKind::PoisonChanged: return "PoisonChanged";
        case EventKind::RelicTriggered: return "RelicTriggered";
        case EventKind::EnemyIntentChanged: return "EnemyIntentChanged";
        case EventKind::EnemyAction: return "EnemyAction";
        case EventKind::UnitDied: return "UnitDied";
        case EventKind::BattleEnded: return "BattleEnded";
        case EventKind::PowerActivated: return "PowerActivated";
        case EventKind::AttackCountChanged: return "AttackCountChanged";
        case EventKind::StatusChanged: return "StatusChanged";
        case EventKind::EnemyPhaseChanged: return "EnemyPhaseChanged";
        case EventKind::VictoryDecided: return "VictoryDecided";
    }
    return "";
}

bool parseEventKind(const std::string& name, EventKind& out) noexcept {
    if (name == "BattleStarted") { out = EventKind::BattleStarted; return true; }
    if (name == "TurnStarted") { out = EventKind::TurnStarted; return true; }
    if (name == "TurnEnded") { out = EventKind::TurnEnded; return true; }
    if (name == "CardDrawn") { out = EventKind::CardDrawn; return true; }
    if (name == "CardPlayed") { out = EventKind::CardPlayed; return true; }
    if (name == "CardDiscarded") { out = EventKind::CardDiscarded; return true; }
    if (name == "CardExhausted") { out = EventKind::CardExhausted; return true; }
    if (name == "DeckShuffled") { out = EventKind::DeckShuffled; return true; }
    if (name == "EnergyChanged") { out = EventKind::EnergyChanged; return true; }
    if (name == "DamageDealt") { out = EventKind::DamageDealt; return true; }
    if (name == "BlockGained") { out = EventKind::BlockGained; return true; }
    if (name == "BlockLost") { out = EventKind::BlockLost; return true; }
    if (name == "HpLost") { out = EventKind::HpLost; return true; }
    if (name == "HpHealed") { out = EventKind::HpHealed; return true; }
    if (name == "PoisonChanged") { out = EventKind::PoisonChanged; return true; }
    if (name == "RelicTriggered") { out = EventKind::RelicTriggered; return true; }
    if (name == "EnemyIntentChanged") { out = EventKind::EnemyIntentChanged; return true; }
    if (name == "EnemyAction") { out = EventKind::EnemyAction; return true; }
    if (name == "UnitDied") { out = EventKind::UnitDied; return true; }
    if (name == "BattleEnded") { out = EventKind::BattleEnded; return true; }
    if (name == "PowerActivated") { out = EventKind::PowerActivated; return true; }
    if (name == "AttackCountChanged") { out = EventKind::AttackCountChanged; return true; }
    if (name == "StatusChanged") { out = EventKind::StatusChanged; return true; }
    if (name == "EnemyPhaseChanged") { out = EventKind::EnemyPhaseChanged; return true; }
    if (name == "VictoryDecided") { out = EventKind::VictoryDecided; return true; }
    return false;
}

namespace {

template <typename Unsigned>
bool parsePositiveUnsigned(const std::string& token, Unsigned& value) {
    if (token.empty()) return false;
    Unsigned parsed = 0;
    for (char c : token) {
        if (c < '0' || c > '9') return false;
        const auto digit = static_cast<Unsigned>(c - '0');
        if (parsed > (std::numeric_limits<Unsigned>::max() - digit) / 10) return false;
        parsed = static_cast<Unsigned>(parsed * 10 + digit);
    }
    if (parsed == 0) return false;
    value = parsed;
    return true;
}

void appendJsonString(std::string& out, const std::string& text) {
    static constexpr char hex[] = "0123456789abcdef";
    out.push_back('"');
    for (unsigned char ch : text) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    out += "\\u00";
                    out.push_back(hex[(ch >> 4) & 0x0F]);
                    out.push_back(hex[ch & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}

void appendCard(std::string& out, const CardView& card) {
    out += "{\"id\":";
    out += std::to_string(card.id);
    out += ",\"def\":";
    appendJsonString(out, card.definitionId);
    out.push_back('}');
}

void appendCardList(std::string& out, const std::vector<CardView>& cards) {
    out.push_back('[');
    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (i > 0) out.push_back(',');
        appendCard(out, cards[i]);
    }
    out.push_back(']');
}

void appendUnitFields(std::string& out, const UnitView& unit) {
    out += "\"id\":";
    out += std::to_string(unit.id);
    out += ",\"hp\":";
    out += std::to_string(unit.hp);
    out += ",\"maxHp\":";
    out += std::to_string(unit.maxHp);
    out += ",\"block\":";
    out += std::to_string(unit.block);
    out += ",\"poison\":";
    out += std::to_string(unit.poison);
    out += ",\"retain\":";
    out += std::to_string(unit.blockRetainPercent);
    if (unit.strength != 0) {
        out += ",\"str\":";
        out += std::to_string(unit.strength);
    }
    if (unit.dexterity != 0) {
        out += ",\"dex\":";
        out += std::to_string(unit.dexterity);
    }
    if (unit.vulnerable != 0) {
        out += ",\"vuln\":";
        out += std::to_string(unit.vulnerable);
    }
    if (unit.weak != 0) {
        out += ",\"weak\":";
        out += std::to_string(unit.weak);
    }
    if (unit.metallicize != 0) {
        out += ",\"met\":";
        out += std::to_string(unit.metallicize);
    }
    if (unit.barricade) {
        out += ",\"bar\":true";
    }
    if (unit.noxiousFumes != 0) {
        out += ",\"fumes\":";
        out += std::to_string(unit.noxiousFumes);
    }
}

void appendIntent(std::string& out, const EnemyIntentView& intent) {
    out += "{\"act\":";
    appendJsonString(out, intent.actionId);
    out += ",\"type\":";
    out += std::to_string(static_cast<int>(intent.type));
    out += ",\"targets\":[";
    for (std::size_t i = 0; i < intent.targetIds.size(); ++i) {
        if (i > 0) out.push_back(',');
        out += std::to_string(intent.targetIds[i]);
    }
    out.push_back(']');
    if (intent.amount.has_value()) {
        out += ",\"amt\":";
        out += std::to_string(*intent.amount);
    }
    if (!intent.estimatedDamageByTarget.empty()) {
        out += ",\"est\":[";
        for (std::size_t i = 0; i < intent.estimatedDamageByTarget.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += std::to_string(intent.estimatedDamageByTarget[i]);
        }
        out.push_back(']');
    }
    out.push_back('}');
}

void appendEvent(std::string& out, const EventView& ev) {
    out += "{\"seq\":";
    out += std::to_string(ev.sequence);
    out += ",\"rev\":";
    out += std::to_string(ev.revision);
    out += ",\"r\":";
    out += std::to_string(ev.round);
    out += ",\"k\":";
    appendJsonString(out, eventKindName(ev.kind));
    if (ev.sourceId.has_value()) {
        out += ",\"src\":";
        out += std::to_string(*ev.sourceId);
    }
    if (ev.sourceCardInstanceId.has_value()) {
        out += ",\"scid\":";
        out += std::to_string(*ev.sourceCardInstanceId);
    }
    if (ev.sourceRelicId.has_value()) {
        out += ",\"srel\":";
        appendJsonString(out, *ev.sourceRelicId);
    }
    if (ev.unitId != 0) {
        out += ",\"u\":";
        out += std::to_string(ev.unitId);
    }
    if (ev.targetId.has_value()) {
        out += ",\"t\":";
        out += std::to_string(*ev.targetId);
    }
    if (ev.cardInstanceId != 0) {
        out += ",\"cid\":";
        out += std::to_string(ev.cardInstanceId);
    }
    if (!ev.text.empty()) {
        out += ",\"txt\":";
        appendJsonString(out, ev.text);
    }
    if (ev.count != 0) {
        out += ",\"cnt\":";
        out += std::to_string(ev.count);
    }
    if (ev.kind == EventKind::StatusChanged) {
        out += ",\"st\":";
        appendJsonString(out, statusTypeName(ev.statusType));
    }
    if (ev.v1 != 0) {
        out += ",\"v1\":";
        out += std::to_string(ev.v1);
    }
    if (ev.v2 != 0) {
        out += ",\"v2\":";
        out += std::to_string(ev.v2);
    }
    if (ev.v3 != 0) {
        out += ",\"v3\":";
        out += std::to_string(ev.v3);
    }
    if (ev.intent.has_value()) {
        out += ",\"int\":";
        appendIntent(out, *ev.intent);
    }
    out.push_back('}');
}

std::string serializeViewPrefix(const View& view) {
    std::string out;
    out.reserve(1024);
    out += "{\"v\":";
    out += std::to_string(view.version);
    out += ",\"rules\":{\"e\":";
    out += std::to_string(view.rules.energyPerTurn);
    out += ",\"c\":";
    out += std::to_string(view.rules.cardsPerTurn);
    out += ",\"h\":";
    out += std::to_string(view.rules.maxHandSize);
    out += "},\"round\":";
    out += std::to_string(view.round);
    out += ",\"brev\":";
    out += std::to_string(view.battleRevision);
    out += ",\"phase\":";
    out += std::to_string(static_cast<int>(view.phase));
    out += ",\"out\":";
    out += std::to_string(static_cast<int>(view.outcome));
    out += ",\"viewer\":";
    out += std::to_string(view.viewerPlayerId);

    out += ",\"players\":[";
    for (std::size_t i = 0; i < view.players.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& p = view.players[i];
        out.push_back('{');
        appendUnitFields(out, p.unit);
        out += ",\"char\":";
        appendJsonString(out, p.characterId);
        out += ",\"energy\":";
        out += std::to_string(p.energy);
        out += ",\"ended\":";
        out += p.turnEnded ? "true" : "false";
        if (p.attacksPlayedThisTurn != 0) {
            out += ",\"atk\":";
            out += std::to_string(p.attacksPlayedThisTurn);
        }
        out += ",\"relics\":[";
        for (std::size_t r = 0; r < p.relics.size(); ++r) {
            if (r > 0) out.push_back(',');
            appendJsonString(out, p.relics[r]);
        }
        out += "],\"drawCount\":";
        out += std::to_string(p.drawPileCount);
        if (!p.drawPile.empty()) {
            out += ",\"draw\":";
            appendCardList(out, p.drawPile);
        }
        out += ",\"handCount\":";
        out += std::to_string(p.handCount);
        out += ",\"hand\":";
        appendCardList(out, p.hand);
        out += ",\"discard\":";
        appendCardList(out, p.discardPile);
        out += ",\"exhaust\":";
        appendCardList(out, p.exhaustPile);
        if (!p.activePowers.empty()) {
            out += ",\"powers\":";
            appendCardList(out, p.activePowers);
        }
        out.push_back('}');
    }
    out += "],\"enemies\":[";
    for (std::size_t i = 0; i < view.enemies.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& e = view.enemies[i];
        out.push_back('{');
        appendUnitFields(out, e.unit);
        out += ",\"def\":";
        appendJsonString(out, e.definitionId);
        if (e.phaseIndex != 0) {
            out += ",\"phaseIdx\":";
            out += std::to_string(e.phaseIndex);
        }
        if (e.intent.has_value()) {
            out += ",\"intent\":";
            appendIntent(out, *e.intent);
        }
        out.push_back('}');
    }
    out += "],\"lastSeq\":";
    out += std::to_string(view.latestEventSequence);
    out += ",\"events\":[";
    return out;
}

// Minimal strict JSON DOM for decoding View without third-party dependencies.
struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, std::int64_t, std::uint64_t, std::string, JsonArray, JsonObject> data;

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data); }
    const JsonObject* asObject() const { return std::get_if<JsonObject>(&data); }
    const JsonArray* asArray() const { return std::get_if<JsonArray>(&data); }
    const std::string* asString() const { return std::get_if<std::string>(&data); }
    const bool* asBool() const { return std::get_if<bool>(&data); }

    bool toInt(int& out) const {
        if (const auto* s = std::get_if<std::int64_t>(&data)) {
            if (*s < std::numeric_limits<int>::min() || *s > std::numeric_limits<int>::max()) return false;
            out = static_cast<int>(*s);
            return true;
        }
        if (const auto* u = std::get_if<std::uint64_t>(&data)) {
            if (*u > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) return false;
            out = static_cast<int>(*u);
            return true;
        }
        return false;
    }

    bool toUint32(std::uint32_t& out) const {
        if (const auto* s = std::get_if<std::int64_t>(&data)) {
            if (*s < 0 || *s > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) return false;
            out = static_cast<std::uint32_t>(*s);
            return true;
        }
        if (const auto* u = std::get_if<std::uint64_t>(&data)) {
            if (*u > std::numeric_limits<std::uint32_t>::max()) return false;
            out = static_cast<std::uint32_t>(*u);
            return true;
        }
        return false;
    }

    bool toUint64(std::uint64_t& out) const {
        if (const auto* s = std::get_if<std::int64_t>(&data)) {
            if (*s < 0) return false;
            out = static_cast<std::uint64_t>(*s);
            return true;
        }
        if (const auto* u = std::get_if<std::uint64_t>(&data)) {
            out = *u;
            return true;
        }
        return false;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& input) : text_(input) {}

    bool parse(JsonValue& root) {
        if (!parseValue(root, 0)) return false;
        skipWhitespace();
        return pos_ == text_.size();
    }

private:
    static constexpr int kMaxDepth = 32;
    const std::string& text_;
    std::size_t pos_ = 0;

    void skipWhitespace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
            else break;
        }
    }

    bool consume(const char* literal) {
        std::size_t i = 0;
        while (literal[i] != '\0') {
            if (pos_ + i >= text_.size() || text_[pos_ + i] != literal[i]) return false;
            ++i;
        }
        pos_ += i;
        return true;
    }

    bool parseHex4(std::uint32_t& code) {
        if (pos_ + 4 > text_.size()) return false;
        code = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_++];
            code <<= 4;
            if (c >= '0' && c <= '9') code |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') code |= static_cast<std::uint32_t>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') code |= static_cast<std::uint32_t>(10 + c - 'A');
            else return false;
        }
        return true;
    }

    static void appendUtf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseString(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (pos_ >= text_.size()) return false;
            const char esc = text_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 2 > text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u')
                            return false;
                        pos_ += 2;
                        std::uint32_t low = 0;
                        if (!parseHex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
                        cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool parseInteger(JsonValue& out) {
        bool negative = false;
        if (pos_ < text_.size() && text_[pos_] == '-') {
            negative = true;
            ++pos_;
        }
        if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') return false;
        std::uint64_t mag = 0;
        if (text_[pos_] == '0') {
            ++pos_;
            if (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') return false;
        } else {
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                const auto digit = static_cast<std::uint64_t>(text_[pos_++] - '0');
                if (mag > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) return false;
                mag = mag * 10 + digit;
            }
        }
        if (pos_ < text_.size() && (text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E'))
            return false;
        if (negative) {
            constexpr auto kMinMag = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1;
            if (mag > kMinMag) return false;
            if (mag == kMinMag) out.data = std::numeric_limits<std::int64_t>::min();
            else out.data = -static_cast<std::int64_t>(mag);
        } else {
            out.data = mag;
        }
        return true;
    }

    bool parseArray(JsonValue& out, int depth) {
        ++pos_;  // '['
        JsonArray arr;
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            out.data = std::move(arr);
            return true;
        }
        for (;;) {
            JsonValue elem;
            if (!parseValue(elem, depth + 1)) return false;
            arr.push_back(std::move(elem));
            skipWhitespace();
            if (pos_ >= text_.size()) return false;
            if (text_[pos_] == ']') {
                ++pos_;
                out.data = std::move(arr);
                return true;
            }
            if (text_[pos_] != ',') return false;
            ++pos_;
        }
    }

    bool parseObject(JsonValue& out, int depth) {
        ++pos_;  // '{'
        JsonObject obj;
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            out.data = std::move(obj);
            return true;
        }
        for (;;) {
            skipWhitespace();
            std::string key;
            if (!parseString(key)) return false;
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != ':') return false;
            ++pos_;
            JsonValue val;
            if (!parseValue(val, depth + 1)) return false;
            obj[std::move(key)] = std::move(val);
            skipWhitespace();
            if (pos_ >= text_.size()) return false;
            if (text_[pos_] == '}') {
                ++pos_;
                out.data = std::move(obj);
                return true;
            }
            if (text_[pos_] != ',') return false;
            ++pos_;
        }
    }

    bool parseValue(JsonValue& out, int depth) {
        if (depth > kMaxDepth) return false;
        skipWhitespace();
        if (pos_ >= text_.size()) return false;
        const char c = text_[pos_];
        if (c == '{') return parseObject(out, depth);
        if (c == '[') return parseArray(out, depth);
        if (c == '"') {
            std::string s;
            if (!parseString(s)) return false;
            out.data = std::move(s);
            return true;
        }
        if (c == 't') {
            if (!consume("true")) return false;
            out.data = true;
            return true;
        }
        if (c == 'f') {
            if (!consume("false")) return false;
            out.data = false;
            return true;
        }
        if (c == 'n') {
            if (!consume("null")) return false;
            out.data = nullptr;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return parseInteger(out);
        return false;
    }
};

const JsonValue* findField(const JsonObject& obj, const char* key) {
    const auto it = obj.find(key);
    return it == obj.end() ? nullptr : &it->second;
}

bool readReqInt(const JsonObject& obj, const char* key, int& out) {
    const auto* val = findField(obj, key);
    return val != nullptr && val->toInt(out);
}

bool readOptInt(const JsonObject& obj, const char* key, int& out) {
    const auto* val = findField(obj, key);
    if (val == nullptr) return true;
    return val->toInt(out);
}

bool readReqUint32(const JsonObject& obj, const char* key, std::uint32_t& out) {
    const auto* val = findField(obj, key);
    return val != nullptr && val->toUint32(out);
}

bool readReqUint64(const JsonObject& obj, const char* key, std::uint64_t& out) {
    const auto* val = findField(obj, key);
    return val != nullptr && val->toUint64(out);
}

bool readReqString(const JsonObject& obj, const char* key, std::string& out) {
    const auto* val = findField(obj, key);
    if (val == nullptr || val->asString() == nullptr) return false;
    out = *val->asString();
    return true;
}

bool readReqBool(const JsonObject& obj, const char* key, bool& out) {
    const auto* val = findField(obj, key);
    if (val == nullptr || val->asBool() == nullptr) return false;
    out = *val->asBool();
    return true;
}

bool readOptBool(const JsonObject& obj, const char* key, bool& out) {
    const auto* val = findField(obj, key);
    if (val == nullptr) return true;
    if (val->asBool() == nullptr) return false;
    out = *val->asBool();
    return true;
}

bool decodeUnit(const JsonObject& obj, UnitView& unit) {
    return readReqUint32(obj, "id", unit.id) &&
           readReqInt(obj, "hp", unit.hp) &&
           readReqInt(obj, "maxHp", unit.maxHp) &&
           readReqInt(obj, "block", unit.block) &&
           readReqInt(obj, "poison", unit.poison) &&
           readReqInt(obj, "retain", unit.blockRetainPercent) &&
           readOptInt(obj, "str", unit.strength) &&
           readOptInt(obj, "dex", unit.dexterity) &&
           readOptInt(obj, "vuln", unit.vulnerable) &&
           readOptInt(obj, "weak", unit.weak) &&
           readOptInt(obj, "met", unit.metallicize) &&
           readOptBool(obj, "bar", unit.barricade) &&
           readOptInt(obj, "fumes", unit.noxiousFumes);
}

bool decodeCardListArray(const JsonArray& arr, std::vector<CardView>& cards) {
    cards.clear();
    cards.reserve(arr.size());
    for (const auto& item : arr) {
        const auto* cobj = item.asObject();
        if (cobj == nullptr) return false;
        CardView card;
        if (!readReqUint64(*cobj, "id", card.id) || !readReqString(*cobj, "def", card.definitionId))
            return false;
        cards.push_back(std::move(card));
    }
    return true;
}

bool decodeCardList(const JsonObject& obj, const char* key, std::vector<CardView>& cards) {
    const auto* field = findField(obj, key);
    if (field == nullptr || field->asArray() == nullptr) return false;
    return decodeCardListArray(*field->asArray(), cards);
}

bool decodeOptCardList(const JsonObject& obj, const char* key, std::vector<CardView>& cards) {
    const auto* field = findField(obj, key);
    if (field == nullptr) {
        cards.clear();
        return true;
    }
    if (field->asArray() == nullptr) return false;
    return decodeCardListArray(*field->asArray(), cards);
}

bool decodeIntent(const JsonObject& obj, EnemyIntentView& intent) {
    int typeInt = 0;
    if (!readReqString(obj, "act", intent.actionId) ||
        !readReqInt(obj, "type", typeInt) ||
        typeInt < 0 || typeInt > static_cast<int>(EnemyIntentType::Other)) {
        return false;
    }
    intent.type = static_cast<EnemyIntentType>(typeInt);
    const auto* targets = findField(obj, "targets");
    if (targets == nullptr || targets->asArray() == nullptr) return false;
    intent.targetIds.clear();
    intent.targetIds.reserve(targets->asArray()->size());
    for (const auto& t : *targets->asArray()) {
        std::uint32_t tid = 0;
        if (!t.toUint32(tid)) return false;
        intent.targetIds.push_back(tid);
    }
    if (const auto* amt = findField(obj, "amt")) {
        int val = 0;
        if (!amt->toInt(val)) return false;
        intent.amount = val;
    } else {
        intent.amount = std::nullopt;
    }
    intent.estimatedDamageByTarget.clear();
    if (const auto* est = findField(obj, "est")) {
        if (est->asArray() == nullptr) return false;
        intent.estimatedDamageByTarget.reserve(est->asArray()->size());
        for (const auto& item : *est->asArray()) {
            int dmg = 0;
            if (!item.toInt(dmg)) return false;
            intent.estimatedDamageByTarget.push_back(dmg);
        }
    }
    return true;
}

bool decodeEvent(const JsonObject& obj, EventView& ev) {
    std::string kindName;
    if (!readReqUint64(obj, "seq", ev.sequence) ||
        !readReqUint64(obj, "rev", ev.revision) ||
        !readReqUint32(obj, "r", ev.round) ||
        !readReqString(obj, "k", kindName) ||
        !parseEventKind(kindName, ev.kind)) {
        return false;
    }
    if (const auto* f = findField(obj, "src")) {
        std::uint32_t v = 0;
        if (!f->toUint32(v)) return false;
        ev.sourceId = v;
    }
    if (const auto* f = findField(obj, "scid")) {
        std::uint64_t v = 0;
        if (!f->toUint64(v)) return false;
        ev.sourceCardInstanceId = v;
    }
    if (const auto* f = findField(obj, "srel")) {
        if (f->asString() == nullptr) return false;
        ev.sourceRelicId = *f->asString();
    }
    if (const auto* f = findField(obj, "u")) {
        if (!f->toUint32(ev.unitId)) return false;
    }
    if (const auto* f = findField(obj, "t")) {
        std::uint32_t v = 0;
        if (!f->toUint32(v)) return false;
        ev.targetId = v;
    }
    if (const auto* f = findField(obj, "cid")) {
        if (!f->toUint64(ev.cardInstanceId)) return false;
    }
    if (const auto* f = findField(obj, "txt")) {
        if (f->asString() == nullptr) return false;
        ev.text = *f->asString();
    }
    if (const auto* f = findField(obj, "cnt")) {
        if (!f->toUint64(ev.count)) return false;
    }
    if (ev.kind == EventKind::StatusChanged) {
        std::string stName;
        if (!readReqString(obj, "st", stName) || !parseStatusType(stName, ev.statusType)) {
            return false;
        }
    } else if (const auto* f = findField(obj, "st")) {
        if (f->asString() == nullptr || !parseStatusType(*f->asString(), ev.statusType)) {
            return false;
        }
    }
    if (const auto* f = findField(obj, "v1")) {
        if (!f->toInt(ev.v1)) return false;
    }
    if (const auto* f = findField(obj, "v2")) {
        if (!f->toInt(ev.v2)) return false;
    }
    if (const auto* f = findField(obj, "v3")) {
        if (!f->toInt(ev.v3)) return false;
    }
    if (const auto* f = findField(obj, "int")) {
        if (f->asObject() == nullptr) return false;
        EnemyIntentView intent;
        if (!decodeIntent(*f->asObject(), intent)) return false;
        ev.intent = std::move(intent);
    }
    return true;
}

}  // namespace

std::string encodeCommand(const Command& command) {
    if (command.kind == CommandKind::EndTurn) return "end";
    if (command.cardInstanceId == 0) return {};
    if (command.targetId.has_value() && *command.targetId == 0) return {};
    std::string wire = "play " + std::to_string(command.cardInstanceId);
    if (command.targetId.has_value()) {
        wire += " ";
        wire += std::to_string(*command.targetId);
    }
    return wire;
}

bool decodeCommand(const std::string& wire, Command& out) {
    if (wire.empty() || !isValidPayload(wire)) return false;
    if (wire == "end") {
        out = Command{CommandKind::EndTurn, 0, std::nullopt};
        return true;
    }
    // Strict single-space separation, no leading/trailing whitespace.
    if (wire.front() == ' ' || wire.back() == ' ') return false;
    std::istringstream stream(wire);
    std::string verb, cardToken, targetToken, extra;
    if (!(stream >> verb >> cardToken) || verb != "play") return false;
    std::uint64_t cardId = 0;
    if (!parsePositiveUnsigned(cardToken, cardId)) return false;
    std::optional<std::uint32_t> targetId = std::nullopt;
    if (stream >> targetToken) {
        if (stream >> extra) return false;
        std::uint32_t parsedTarget = 0;
        if (!parsePositiveUnsigned(targetToken, parsedTarget)) return false;
        targetId = parsedTarget;
    }
    // Reject multiple consecutive spaces or tabs by verifying canonical round-trip.
    const Command parsed{CommandKind::PlayCard, cardId, targetId};
    if (encodeCommand(parsed) != wire) return false;
    out = parsed;
    return true;
}

std::string encodeView(const View& view, std::size_t maxBytes) {
    if (maxBytes == 0 || maxBytes > maxPayloadBytes) maxBytes = maxPayloadBytes;
    const std::string prefix = serializeViewPrefix(view);
    static constexpr std::size_t kSuffixLen = 2;  // "]}"
    if (prefix.size() + kSuffixLen > maxBytes) return {};

    // Pre-encode each event so we can keep the maximum newest suffix within maxBytes.
    std::vector<std::string> encodedEvents;
    encodedEvents.reserve(view.recentEvents.size());
    for (const auto& ev : view.recentEvents) {
        std::string item;
        appendEvent(item, ev);
        encodedEvents.push_back(std::move(item));
    }

    const std::size_t budget = maxBytes - prefix.size() - kSuffixLen;
    std::size_t used = 0;
    std::size_t startIdx = encodedEvents.size();
    while (startIdx > 0) {
        const std::size_t next = startIdx - 1;
        const std::size_t add = encodedEvents[next].size() + (startIdx < encodedEvents.size() ? 1 : 0);
        if (used + add > budget) break;
        used += add;
        startIdx = next;
    }

    std::string out;
    out.reserve(prefix.size() + used + kSuffixLen);
    out += prefix;
    for (std::size_t i = startIdx; i < encodedEvents.size(); ++i) {
        if (i > startIdx) out.push_back(',');
        out += encodedEvents[i];
    }
    out += "]}";
    return out;
}

bool decodeView(const std::string& wire, View& out) {
    if (!isValidPayload(wire)) return false;
    JsonValue root;
    JsonParser parser(wire);
    if (!parser.parse(root) || root.asObject() == nullptr) return false;

    const auto& obj = *root.asObject();
    View parsed;
    int phaseInt = 0;
    int outInt = 0;
    if (!readReqInt(obj, "v", parsed.version) || parsed.version != protocolVersion ||
        !readReqUint32(obj, "round", parsed.round) ||
        !readReqUint64(obj, "brev", parsed.battleRevision) ||
        !readReqInt(obj, "phase", phaseInt) || phaseInt < 0 || phaseInt > static_cast<int>(Phase::Finished) ||
        !readReqInt(obj, "out", outInt) || outInt < 0 || outInt > static_cast<int>(Outcome::Defeat) ||
        !readReqUint32(obj, "viewer", parsed.viewerPlayerId) ||
        !readReqUint64(obj, "lastSeq", parsed.latestEventSequence)) {
        return false;
    }
    parsed.phase = static_cast<Phase>(phaseInt);
    parsed.outcome = static_cast<Outcome>(outInt);

    const auto* rulesVal = findField(obj, "rules");
    if (rulesVal == nullptr || rulesVal->asObject() == nullptr) return false;
    if (!readReqInt(*rulesVal->asObject(), "e", parsed.rules.energyPerTurn) ||
        !readReqInt(*rulesVal->asObject(), "c", parsed.rules.cardsPerTurn) ||
        !readReqInt(*rulesVal->asObject(), "h", parsed.rules.maxHandSize)) {
        return false;
    }

    const auto* playersVal = findField(obj, "players");
    if (playersVal == nullptr || playersVal->asArray() == nullptr) return false;
    parsed.players.reserve(playersVal->asArray()->size());
    for (const auto& item : *playersVal->asArray()) {
        const auto* pobj = item.asObject();
        if (pobj == nullptr) return false;
        PlayerView p;
        if (!decodeUnit(*pobj, p.unit) ||
            !readReqString(*pobj, "char", p.characterId) ||
            !readReqInt(*pobj, "energy", p.energy) ||
            !readReqBool(*pobj, "ended", p.turnEnded) ||
            !readOptInt(*pobj, "atk", p.attacksPlayedThisTurn) ||
            !readReqUint32(*pobj, "drawCount", p.drawPileCount) ||
            !decodeOptCardList(*pobj, "draw", p.drawPile) ||
            !readReqUint32(*pobj, "handCount", p.handCount) ||
            !decodeCardList(*pobj, "hand", p.hand) ||
            !decodeCardList(*pobj, "discard", p.discardPile) ||
            !decodeCardList(*pobj, "exhaust", p.exhaustPile) ||
            !decodeOptCardList(*pobj, "powers", p.activePowers)) {
            return false;
        }
        const auto* relicsVal = findField(*pobj, "relics");
        if (relicsVal == nullptr || relicsVal->asArray() == nullptr) return false;
        p.relics.reserve(relicsVal->asArray()->size());
        for (const auto& r : *relicsVal->asArray()) {
            if (r.asString() == nullptr) return false;
            p.relics.push_back(*r.asString());
        }
        parsed.players.push_back(std::move(p));
    }

    const auto* enemiesVal = findField(obj, "enemies");
    if (enemiesVal == nullptr || enemiesVal->asArray() == nullptr) return false;
    parsed.enemies.reserve(enemiesVal->asArray()->size());
    for (const auto& item : *enemiesVal->asArray()) {
        const auto* eobj = item.asObject();
        if (eobj == nullptr) return false;
        EnemyView e;
        if (!decodeUnit(*eobj, e.unit) ||
            !readReqString(*eobj, "def", e.definitionId) ||
            !readOptInt(*eobj, "phaseIdx", e.phaseIndex)) {
            return false;
        }
        if (const auto* intentVal = findField(*eobj, "intent")) {
            if (intentVal->asObject() == nullptr) return false;
            EnemyIntentView intent;
            if (!decodeIntent(*intentVal->asObject(), intent)) return false;
            e.intent = std::move(intent);
        }
        parsed.enemies.push_back(std::move(e));
    }

    const auto* eventsVal = findField(obj, "events");
    if (eventsVal == nullptr || eventsVal->asArray() == nullptr) return false;
    parsed.recentEvents.reserve(eventsVal->asArray()->size());
    for (const auto& item : *eventsVal->asArray()) {
        const auto* evObj = item.asObject();
        if (evObj == nullptr) return false;
        EventView ev;
        if (!decodeEvent(*evObj, ev)) return false;
        parsed.recentEvents.push_back(std::move(ev));
    }

    out = std::move(parsed);
    return true;
}

}  // namespace battle_wire
}  // namespace lan
