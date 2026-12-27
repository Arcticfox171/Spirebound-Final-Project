#include "ui/battle/LanBattleSession.h"

#include "content/ContentRegistration.h"
#include "lan/BattleEngineAdapter.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <random>
#include <sstream>

namespace ui {
namespace {

lan::Config roomConfig(const content::GameplayData& data, std::string key) {
    lan::Config config{"spirebound-coop-5", {}, std::move(key)};
    for (const auto& hero : data.characters()) config.characters.push_back(hero.id);
    return config;
}

using lan::Seat;
using Id = battle::EntityId;
constexpr float idleLimit = 60.0f;

bool playable(const battle::PlayerState& p) { return p.unit.hp > 0 && !p.turnEnded; }

bool waiting(const battle::BattleState& state, Id seat) {
    return state.phase == battle::BattlePhase::PlayerTurn && state.players.size() == 2 &&
           !playable(state.players[seat - 1]) && playable(state.players[2 - seat]);
}

Seat seatOf(Id id) { return id == 1 ? Seat::Host : Seat::Guest; }
}  // namespace

static CoopStats collectStats(const std::vector<battle::BattleEvent>& events,
                              std::size_t count, CoopStats stats = {}) {
    auto role = [&](Id id) -> CoopStats::Role* {
        return id == 1 || id == 2 ? &stats.roles[id - 1] : nullptr;
    };
    // The immutable event log covers the whole battle, including before a takeover.
    for (std::size_t i = 0; i < count; ++i) {
        const auto& event = events[i];
        if (const auto* hit = std::get_if<battle::DamageDealt>(&event.data)) {
            if (auto* target = role(hit->targetId)) target->lost += hit->hpLost;
            else if (auto* source = role(event.sourceId.value_or(0))) source->damage += hit->hpLost;
        } else if (const auto* loss = std::get_if<battle::HpLost>(&event.data)) {
            if (auto* target = role(loss->targetId)) target->lost += loss->amount;
            else if (loss->cause == battle::HpLossCause::Poison) stats.poison += loss->amount;
            else if (auto* source = role(event.sourceId.value_or(0))) source->damage += loss->amount;
        } else if (const auto* block = std::get_if<battle::BlockGained>(&event.data)) {
            if (auto* target = role(block->targetId)) target->block += block->amount;
        } else if (const auto* heal = std::get_if<battle::HpHealed>(&event.data)) {
            if (auto* target = role(heal->targetId)) target->healed += heal->amount;
        } else if (const auto* play = std::get_if<battle::CardPlayed>(&event.data)) {
            if (auto* source = role(play->playerId)) ++source->cards;
        }
    }
    return stats;
}

CoopStats summarizeCoop(const std::vector<battle::BattleEvent>& events) {
    return collectStats(events, events.size());
}

CoopStats LanBattleSession::report() const {
    return collectStats(log_, log_.size(), earlier_);
}

// The original engine stays on the host. The socket seat and the actor it
// currently controls are distinct; only the host authorizes a change.
class CoopMatch final : public lan::Battle {
public:
    CoopMatch(const lan::Session& network, battle::ContentRegistry data, lan::BattleAdapterOptions options)
        : network_(network), battle_(std::move(data), std::move(options)) {}

    std::string start(const std::array<lan::Player, 2>& players) override {
        const auto error = battle_.start(players);
        if (error.empty()) {
            controller_ = active_ = 0;
            withdrawn_ = false;
            idle = 0;
        }
        return error;
    }

    bool finished() const override { return battle_.finished(); }
    std::uint64_t actionEpoch() const override { return battle_.actionEpoch(); }

    std::string viewFor(Seat viewer) const override {
        const auto id = lan::BattleEngineAdapter::seatToEntityId(viewer);
        const auto view = battle_.viewFor(id == controller_ ? seatOf(active_) : viewer);
        if (view.empty()) return {};
        // Seat-specific projection keeps the other hand private until takeover.
        const auto mode = !controller_ ? "pair" : withdrawn_ ? "solo" : "both";
        return mode + std::to_string(controller_) + " " + view;
    }

    bool restorePair() {
        if (withdrawn_ && !battle_.returnPlayer(seatOf(3 - controller_))) return false;
        controller_ = active_ = 0;
        withdrawn_ = false;
        idle = 0;
        return true;
    }

    std::string resumeGuest() override {
        if (!restorePair()) return {};
        // Send only the visible log window. Older events still count in the report.
        auto view = battle_.checkpoint(Seat::Guest, 80);
        for (;;) {
            const auto count = battle_.log().size() - view.recentEvents.size();
            const auto stats = collectStats(battle_.log(), count);
            std::ostringstream header;
            header << "pair0 resume " << count << ' ' << stats.poison << ' ';
            for (const auto& s : stats.roles)
                header << s.damage << ' ' << s.block << ' ' << s.lost << ' '
                       << s.healed << ' ' << s.cards << ' ';
            const auto prefix = header.str();
            const auto body = lan::battle_wire::encodeView(view, lan::maxPayloadBytes - prefix.size());
            if (!body.empty()) return prefix + body;
            if (view.recentEvents.empty()) return {};
            view.recentEvents.erase(view.recentEvents.begin(),
                                    view.recentEvents.begin() + (view.recentEvents.size() + 1) / 2);
        }
    }

    std::string act(Seat actor, const std::string& command) override {
        if (actor == Seat::Host && network_.guestAbsent()) {
            if (command == "recover_host" && controller_ == 2) {
                if (!restorePair()) return "invalid_player";
                return continueAs(1, false);
            }
            if (!controller_ && (command == "offline_solo" || command == "offline_both"))
                return continueAs(1, command == "offline_solo");
        }
        const auto id = lan::BattleEngineAdapter::seatToEntityId(actor);
        if (controller_ && controller_ != id) return "observing";
        if (command == "withdraw" || command == "takeover" || command == "wait") {
            if (controller_ || idle < idleLimit || !waiting(battle_.state(), id))
                return "stale_action";
            if (command == "wait") {
                idle = 0;
                return {};
            }
            return continueAs(id, command == "withdraw");
        }
        const Id player = controller_ ? active_ : id;
        // A delayed click must never be applied to the newly selected hand.
        if (command.substr(0, 2) != std::to_string(player) + " ") return "stale_action";
        if (command.substr(2) == "switch") {
            if (!controller_ || withdrawn_ || !playable(battle_.state().players[2 - player]))
                return "stale_action";
            active_ = 3 - player;
            return {};
        }
        const auto round = battle_.state().round;
        auto error = battle_.act(seatOf(player), command.substr(2));
        if (error.empty()) {
            idle = 0;
            if (controller_ && !finished()) {
                if (battle_.state().round != round) active_ = controller_;
                if (!playable(battle_.state().players[active_ - 1])) active_ = 3 - active_;
            }
        }
        return error;
    }

    // A disconnected guest does not require the idle delay.
    std::string continueAs(Id id, bool withdraw) {
        if (withdraw) {
            const auto error = battle_.withdraw(seatOf(3 - id));
            if (!error.empty()) return error;
        }
        controller_ = id;
        withdrawn_ = withdraw;
        active_ = playable(battle_.state().players[id - 1]) || withdraw ? id : 3 - id;
        idle = 0;
        return {};
    }

    void tick(lan::Session& net, float dt) {
        if (controller_ || dt <= 0 || !(waiting(battle_.state(), 1) || waiting(battle_.state(), 2)))
            return;
        idle = std::min(idleLimit, idle + dt);
        if (idle >= idleLimit - 15) net.setCountdown(static_cast<int>(std::ceil(idleLimit - idle)));
    }

private:
    float idle = 0;
    const lan::Session& network_;
    lan::BattleEngineAdapter battle_;
    Id controller_ = 0;
    Id active_ = 0;
    bool withdrawn_ = false;
};

CoopRoom::~CoopRoom() = default;

std::string CoopRoom::newKey() {
    std::random_device random;
    std::string key;
    constexpr char digits[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) key.push_back(digits[random() & 15]);
    return key;
}

CoopRoom::CoopRoom(std::string key)
    : data(std::make_shared<content::GameplayData>()), network(roomConfig(*data, std::move(key))) {}

bool CoopRoom::host(std::uint16_t listen_port) {
    if (!engine_) {
        lan::BattleAdapterOptions options;
        options.randomizeZeroSeed = true;
        options.buildConfig = [](const auto& players, const auto& content) {
            return lan::makeDefaultCoopConfig(players, content, {{"guardian"}});
        };
        engine_ = std::make_unique<CoopMatch>(
            network, content::makeContentRegistry(data), std::move(options));
    }
    return network.host(listen_port, *engine_);
}

std::string roomMessage(const std::string& code) {
    if (code == "listen_failed") return "无法创建房间，请检查端口是否已被占用。";
    if (code == "connect_failed" || code == "join_timeout")
        return "连接失败，请核对房主 IP、网络和防火墙设置。";
    if (code == "version_mismatch")
        return "双方版本或联机模式不一致，请使用同一版本并进入同一模式。";
    if (code == "room_full") return "房间已满，请换一个房间。";
    if (code == "seat_reserved") return "本场座位已保留，请从原设备重新加入。";
    if (code == "rejoin_declined") return "房主拒绝了本次重连申请。";
    if (code == "rejoin_timeout") return "房主未在 30 秒内确认，可重新申请。";
    if (code == "peer_timeout") return "连接超时，请重新加入房间。";
    if (code == "peer_closed" || code == "send_failed") return "对方已离开房间。";
    if (code == "not_ready" || code == "waiting_for_guest") return "请等待双方加入并准备。";
    if (code == "pick_first") return "请先选择角色。";
    if (code == "stale_action") return "回合已经更新，请重新操作。";
    if (code == "invalid_battle_view" || code == "bad_snapshot")
        return "战斗同步失败，请重新准备或加入。";
    if (code == "not_enough_energy") return "能量不足。";
    if (code == "card_not_in_hand") return "这张牌不在你的手牌中。";
    if (code == "invalid_target") return "请选择有效目标。";
    if (code == "turn_already_ended") return "本回合已结束，请等待队友。";
    if (code == "player_dead") return "你已阵亡，正在观战。";
    if (code == "observing") return "队友正在继续战斗，你已转为观战。";
    if (code == "invalid_player") return "只能操作自己的角色。";
    if (code == "not_playing") return "当前战斗已结束。";
    return "联机操作失败（" + code + "）";
}

LanBattleSession::LanBattleSession(std::shared_ptr<CoopRoom> room,
                                   std::function<void(std::string)> on_interrupted)
    : ContentBattleSession(room->data),
      room_(std::move(room)),
      on_interrupted_(std::move(on_interrupted)),
      seat_(lan::BattleEngineAdapter::seatToEntityId(
          room_->network.isHost() ? lan::Seat::Host : lan::Seat::Guest)), player_id_(seat_) {
    refresh();
}

bool LanBattleSession::refresh() {
    const auto& snapshot = room_->network.state();
    if (snapshot.phase != lan::Phase::Playing && snapshot.phase != lan::Phase::Finished)
        return false;
    if (snapshot.revision == room_revision_) return true;

    if (!applyView(snapshot.battleView)) return false;
    room_revision_ = snapshot.revision;
    return (snapshot.phase == lan::Phase::Finished) == isFinished();
}

bool LanBattleSession::applyView(const std::string& payload) {
    if (payload.size() < 7 || payload[5] != ' ') return false;
    const auto mode = payload.substr(0, 4);
    const Id owner = payload[4] - '0';
    if (mode == "pair") {
        if (owner != 0) return false;
    } else if ((mode != "solo" && mode != "both") || (owner != 1 && owner != 2)) {
        return false;
    }
    auto body = payload.substr(6);
    const bool resume = body.compare(0, 7, "resume ") == 0;
    std::uint64_t sequence = log_.empty() ? 0 : log_.back().sequence;
    CoopStats earlier;
    if (resume) {
        if (seat_ != 2 || state_.revision || owner) return false;
        std::istringstream input(body.substr(7));
        if (!(input >> sequence >> earlier.poison)) return false;
        for (auto& s : earlier.roles) {
            if (!(input >> s.damage >> s.block >> s.lost >> s.healed >> s.cards)) return false;
        }
        if (input.get() != ' ' || !std::getline(input, body)) return false;
    }
    lan::battle_wire::View view;
    if (!lan::battle_wire::decodeView(body, view) ||
        (view.viewerPlayerId != seat_ && !(mode == "both" && owner == seat_ &&
                                          view.viewerPlayerId == 3 - seat_)) ||
        view.players.size() != 2 || view.enemies.empty() || !view.battleRevision ||
        view.players[0].unit.id != 1 || view.players[1].unit.id != 2 ||
        (!resume && view.battleRevision != state_.revision + 1 &&
         !(view.battleRevision == state_.revision && mode != "solo"))) return false;

    auto events = view.battleRevision == state_.revision
        ? std::vector<battle::BattleEvent>{} : lan::toBattleEvents(view);
    for (const auto& event : events) {
        if (event.revision > view.battleRevision || (!resume && event.revision != view.battleRevision) ||
            event.sequence != ++sequence) return false;
    }
    if (sequence != view.latestEventSequence) return false;
    if (resume) {
        rejoined_ = true;
        earlier_ = earlier;
    }
    // A wait has no projection change. Returning control to the guest does.
    if (view.battleRevision == state_.revision && !owner && !controller_ && !offline_) return true;

    controller_ = owner;
    withdrawn_ = mode == "solo" ? 3 - owner : 0;
    player_id_ = view.viewerPlayerId;
    state_ = lan::toBattleState(view);
    log_.insert(log_.end(), events.begin(), events.end());
    if (update_listener_) update_listener_(state_, events);
    return true;
}

battle::ValidationResult LanBattleSession::reject(const std::string& code) {
    const battle::ValidationResult result{
        lan::battleErrorFromCode(code).value_or(battle::BattleError::WrongPhase),
        roomMessage(code)};
    if (feedback_listener_) feedback_listener_(result);
    return result;
}

battle::ValidationResult LanBattleSession::send(const std::string& command) {
    if (closed_ || isFinished()) return reject("not_playing");
    auto& net = room_->network;
    if (!net.act(command)) return reject(net.takeNotice());
    if (net.isHost() && !refresh()) interrupt(roomMessage("bad_snapshot"));
    return {};
}

battle::ValidationResult LanBattleSession::submitCommand(const battle::BattleCommand& command) {
    if (observing() || prompt() != CoopPrompt::None || command.playerId != player_id_) return reject("invalid_player");
    return send(std::to_string(player_id_) + " " + lan::toWireCommand(command));
}

bool LanBattleSession::waitingForPeer() const {
    return !offline_ && !controller_ && waiting(state_, seat_);
}

CoopPrompt LanBattleSession::prompt() const {
    if (closed_ || isFinished()) return CoopPrompt::None;
    if (offline_ && room_->network.rejoinPending()) return CoopPrompt::Rejoin;
    if (deciding_) return CoopPrompt::Disconnected;
    return waitingForPeer() && room_->network.state().countdown == 0
        ? CoopPrompt::Idle : CoopPrompt::None;
}

int LanBattleSession::countdown() const {
    if (closed_ || offline_ || controller_) return 0;
    return std::max(0, room_->network.state().countdown);
}

bool LanBattleSession::canWithdraw() const {
    return state_.players.size() == 2 && state_.players[seat_ - 1].unit.hp > 0;
}

bool LanBattleSession::canSwitch() const {
    return takingOver() && !deciding_ && !isFinished() && playable(state_.players[2 - player_id_]);
}

void LanBattleSession::switchCharacter() {
    if (canSwitch() && prompt() == CoopPrompt::None) send(std::to_string(player_id_) + " switch");
}

void LanBattleSession::choose(CoopChoice choice) {
    const auto reason = prompt();
    if (reason == CoopPrompt::None) return;
    if (reason == CoopPrompt::Rejoin) {
        if (choice != CoopChoice::Accept && choice != CoopChoice::Decline) return;
        auto& net = room_->network;
        if (!net.answerRejoin(choice == CoopChoice::Accept)) {
            reject("invalid_battle_view");
        } else if (choice == CoopChoice::Accept) {
            offline_ = deciding_ = false;
            rejoined_ = true;
            if (!refresh()) interrupt(roomMessage("bad_snapshot"));
        }
        return;
    }
    switch (choice) {
        case CoopChoice::Accept:
        case CoopChoice::Decline:
            break;
        case CoopChoice::Wait:
            if (reason == CoopPrompt::Idle) send("wait");
            break;
        case CoopChoice::Leave:
            interrupt("已退出合作战斗。");
            break;
        case CoopChoice::Withdraw:
            if (canWithdraw() && send(deciding_ ? "offline_solo" : "withdraw").succeeded())
                deciding_ = false;
            break;
        case CoopChoice::TakeOver:
            if (send(deciding_ ? "offline_both" : "takeover").succeeded()) deciding_ = false;
            break;
    }
}

void LanBattleSession::interrupt(std::string message) {
    closed_ = true;
    room_->network.leave();
    if (on_interrupted_) {
        auto callback = std::exchange(on_interrupted_, nullptr);
        callback(std::move(message));
    }
}

void LanBattleSession::poll(float dt) {
    if (closed_) return;
    auto& net = room_->network;
    net.poll();
    if (isFinished()) return;
    const auto code = net.takeNotice();
    const auto before = room_revision_;
    if (!refresh()) {
        const bool lostHost = seat_ == 2 && net.state().phase == lan::Phase::Offline &&
                              code != "bad_snapshot";
        interrupt(lostHost ? "连接已断开。若房主仍在战斗，可申请重连。" : roomMessage("bad_snapshot"));
        return;
    }
    if (net.guestAbsent()) {
        if (!offline_) {
            offline_ = true;
            deciding_ = !controller_ && state_.players[1].unit.hp > 0;
            // Guest may have been driving both roles when the socket dropped.
            if (observing()) send("recover_host");
        }
        return;
    }
    if (seat_ == 1 && room_revision_ == before && !isFinished())
        room_->engine_->tick(net, dt);
    if (!code.empty()) reject(code);
}

}  // namespace ui
