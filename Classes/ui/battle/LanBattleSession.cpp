#include "ui/battle/LanBattleSession.h"

#include "content/ContentRegistration.h"
#include "lan/BattleEngineAdapter.h"

#include <utility>

namespace ui {
namespace {

lan::Config roomConfig(const content::GameplayData& data) {
    lan::Config config{"spirebound-v2", {}};
    for (const auto& hero : data.characters()) config.characters.push_back(hero.id);
    return config;
}

}  // namespace

CoopRoom::CoopRoom()
    : data(std::make_shared<content::GameplayData>()), network(roomConfig(*data)) {}

bool CoopRoom::host(std::uint16_t listen_port) {
    if (!engine_) {
        lan::BattleAdapterOptions options;
        options.randomizeZeroSeed = true;
        options.buildConfig = [](const auto& players, const auto& content) {
            return lan::makeDefaultCoopConfig(players, content, {{"guardian"}});
        };
        engine_ = std::make_unique<lan::BattleEngineAdapter>(
            content::makeContentRegistry(data), std::move(options));
    }
    return network.host(listen_port, *engine_);
}

std::string roomMessage(const std::string& code) {
    if (code == "listen_failed") return "无法创建房间，请检查端口是否已被占用。";
    if (code == "connect_failed" || code == "join_timeout")
        return "连接失败，请核对房主 IP、网络和防火墙设置。";
    if (code == "version_mismatch") return "双方游戏版本不一致，请使用同一版本。";
    if (code == "room_full") return "房间已满，请换一个房间。";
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
    if (code == "invalid_player") return "只能操作自己的角色。";
    if (code == "not_playing") return "当前战斗已结束。";
    return "联机操作失败（" + code + "）";
}

LanBattleSession::LanBattleSession(std::shared_ptr<CoopRoom> room,
                                   std::function<void(std::string)> on_interrupted)
    : ContentBattleSession(room->data),
      room_(std::move(room)),
      on_interrupted_(std::move(on_interrupted)),
      player_id_(lan::BattleEngineAdapter::seatToEntityId(
          room_->network.isHost() ? lan::Seat::Host : lan::Seat::Guest)) {
    refresh();
}

bool LanBattleSession::refresh() {
    const auto& snapshot = room_->network.state();
    if (snapshot.phase != lan::Phase::Playing && snapshot.phase != lan::Phase::Finished)
        return false;
    if (snapshot.revision == room_revision_) return true;

    lan::battle_wire::View view;
    if (!lan::battle_wire::decodeView(snapshot.battleView, view) ||
        view.viewerPlayerId != player_id_ || view.players.size() != 2 || view.enemies.empty() ||
        view.players[0].unit.id != 1 || view.players[1].unit.id != 2 ||
        view.battleRevision != state_.revision + 1 ||
        (snapshot.phase == lan::Phase::Finished) != (view.phase == lan::battle_wire::Phase::Finished)) {
        return false;
    }

    auto events = lan::toBattleEvents(view);
    auto sequence = log_.empty() ? 0 : log_.back().sequence;
    for (const auto& event : events) {
        if (event.revision != view.battleRevision || event.sequence != ++sequence) return false;
    }
    if (sequence != view.latestEventSequence) return false;

    room_revision_ = snapshot.revision;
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

battle::ValidationResult LanBattleSession::submitCommand(const battle::BattleCommand& command) {
    if (command.playerId != player_id_) return reject("invalid_player");
    if (isFinished()) return reject("not_playing");
    auto& net = room_->network;
    if (!net.act(lan::toWireCommand(command))) return reject(net.takeNotice());
    // The guest only queued the operation. The host already has the new view.
    if (net.isHost() && !refresh()) return reject("bad_snapshot");
    return {};
}

void LanBattleSession::poll(float) {
    auto& net = room_->network;
    net.poll();
    if (isFinished()) return;
    auto code = net.takeNotice();
    if (!refresh()) {
        if (net.state().phase == lan::Phase::Playing || net.state().phase == lan::Phase::Finished) {
            net.leave();
            code = "bad_snapshot";
        }
        if (on_interrupted_) {
            auto callback = std::exchange(on_interrupted_, nullptr);
            callback(roomMessage(code.empty() ? "peer_closed" : code));
        }
        return;
    }
    if (!code.empty()) reject(code);
}

}  // namespace ui
