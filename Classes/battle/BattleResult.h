#pragma once

#include "BattleEvent.h"
#include "BattleState.h"

#include <string>
#include <vector>

namespace battle {

enum class BattleError {
    None,
    InvalidConfig,          // 开战配置的数量或数值不符合约束。
    InvalidContent,         // 引用的定义缺失，或内容回调失败、返回无效意图或效果。
    BattleNotStarted,
    BattleAlreadyStarted,   // 该引擎已成功开战，重复调用 startBattle。
    BattleAlreadyFinished,
    WrongPhase,
    InvalidPlayer,          // ID 不在本场玩家列表中。
    PlayerDead,
    TurnAlreadyEnded,
    CardNotInHand,
    NotEnoughEnergy,
    InvalidTarget
};

struct ValidationResult {
    BattleError error = BattleError::None;  // None 表示成功。
    std::string message;                   // 失败原因，面向调用者阅读。

    [[nodiscard]] bool succeeded() const noexcept;
};

// startBattle 和 execute 要么完整提交，要么返回业务失败并保留全部运行时状态。
// 失败保留战斗状态（含回合、阶段和 revision）、随机数生成器、单位和卡牌实例 ID 的分配进度、
// 日志、事件序号及其他会影响后续结算的内部状态。内存分配失败等系统级异常允许传播。
struct BattleResult {
    ValidationResult status;         // 通过 status.succeeded() 查询操作是否成功。
    BattleState state;               // 独立状态副本。失败时返回操作前的状态。
    std::vector<BattleEvent> events;  // 本次成功提交的事件，按 sequence 排列。失败时为空。
};

}  // namespace battle
