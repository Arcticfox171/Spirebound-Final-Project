#pragma once

#include "BattleTypes.h"

#include <optional>
#include <variant>

namespace battle {

struct PlayCard {
    CardInstanceId cardInstanceId = 0;  // 必须在提交操作的玩家手中。
    std::optional<EntityId> targetId = std::nullopt;  // 是否填写由卡牌的 TargetType 决定。
};

// 锁定该玩家在当前共同玩家阶段的后续操作。
struct EndTurn {};

using BattleOperation = std::variant<PlayCard, EndTurn>;

struct BattleCommand {
    EntityId playerId = 0;  // 执行操作的战斗内玩家 ID。
    BattleOperation operation;
};

}  // namespace battle
