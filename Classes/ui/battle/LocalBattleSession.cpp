#include "ui/battle/LocalBattleSession.h"

#include "content/ContentRegistration.h"

#include <utility>

namespace ui {

LocalBattleSession::LocalBattleSession(std::shared_ptr<const content::GameplayData> data,
                                       const battle::BattleConfig& config,
                                       battle::EntityId local_player_id,
                                       bool multiplayer)
    : ContentBattleSession(std::move(data)),
      engine_(content::makeContentRegistry(data_)),
      local_player_id_(local_player_id),
      multiplayer_(multiplayer) {
    const auto start_result = engine_.startBattle(config);
    startup_status_ = start_result.status;
}

battle::ValidationResult LocalBattleSession::submitCommand(const battle::BattleCommand& command) {
    const auto result = engine_.execute(command);
    if (!result.status.succeeded()) {
        if (feedback_listener_) {
            feedback_listener_(result.status);
        }
        return result.status;
    }

    if (update_listener_) {
        update_listener_(engine_.getState(), result.events);
    }
    return result.status;
}

}  // namespace ui
