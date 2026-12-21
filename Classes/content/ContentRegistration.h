#pragma once

#include "battle/ContentRegistry.h"

#include <memory>

namespace content {

class GameplayData;

// 根据 GameplayData 构建完整的战斗内容注册表（供单机与联机房主构造 BattleEngine，注册失败时抛异常）
battle::ContentRegistry makeContentRegistry(std::shared_ptr<const GameplayData> data);

}  // namespace content
