#pragma once

#include "BattleEffect.h"
#include "BattleEvent.h"
#include "BattleState.h"
#include "BattleTypes.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace battle {

// 内容回调在引擎内同步执行，仅根据传入的只读数据和固定内容生成返回值。
// 同一输入应得到相同输出。禁止修改状态、访问随机源、调用界面或网络，以及重入引擎。
// 参数引用仅在调用期间有效。
using CardEffectGenerator = std::function<std::vector<BattleEffect>(
    const BattleState& state, EntityId playerId, const CardInstance& card,
    std::optional<EntityId> targetId)>;

struct CardDefinition {
    CardId id;
    std::string name;
    std::string description;
    CardType type = CardType::Skill;
    int cost = 0;  // 固定且非负的能量费用。
    TargetType targetType = TargetType::None;
    bool exhaust = false;  // 为 true 时，打出后进入消耗牌堆。
    // 扣除能量并移出手牌后调用。targetId 已按 TargetType 解析。
    // 可读取当前中毒等数值，返回按顺序结算的一组效果，空列表表示无效果。
    CardEffectGenerator generateEffects;
};

// 由内容模块提供的静态角色定义，用于构建新冒险的初始配置。
// 进入战斗时使用 PlayerSetup 的实际生命值、牌组和遗物。
struct CharacterDefinition {
    CharacterId id;
    std::string name;
    std::string description;

    int maxHp = 0;  // 角色初始最大生命值，必填且为正值。
    int blockRetainPercent = 0;  // [0, 100] 内的默认保留比例，可由 PlayerSetup 覆盖。

    std::vector<CardId> startingDeck;     // 初始牌组，允许重复卡牌定义 ID。
    std::vector<RelicId> startingRelics;  // 初始遗物及持有顺序，各 ID 须唯一。
};

// 按当前生命值、其他战斗数据及行动历史生成预测。忽略缓存的意图，生成过程不推进行动历史。
// 回调必须确定且无副作用，对相同输入返回相同意图。
using EnemyIntentGenerator = std::function<EnemyIntent(
    const BattleState& state, const EnemyState& enemy)>;

// 根据行动前最终确定的意图返回有序效果，此时尚未记录本次行动的历史。
// 实际攻击目标须与 targetIds 一致。若提供 amount，对应效果的基础数值须与预告一致，
// 格挡吸收等结算修正由引擎负责。
using EnemyEffectGenerator = std::function<std::vector<BattleEffect>(
    const BattleState& state, const EnemyState& enemy, const EnemyIntent& intent)>;

struct EnemyDefinition {
    EnemyId id;
    std::string name;
    int maxHp = 0;  // 必填，取正值。
    // 初始化、成功玩家操作后和实际行动前均可调用。actionId 须非空，待机也可有独立 ID。
    // targetIds 中的单位须在场且存活，显式提供的 amount 须为非负数。
    EnemyIntentGenerator generateIntent;
    EnemyEffectGenerator generateEffects;
};

enum class RelicTrigger {
    BattleStarted,
    CardPlayed,
    TurnEnded  // 玩家 EndTurn 产生的原始回合结束事件。
};

// 只读取结算前的战斗状态和原始触发事件。返回空列表表示跳过本次触发。
// 返回的原子效果不会递归派生新的开战、出牌或回合结束触发。
using RelicEffectGenerator = std::function<std::vector<BattleEffect>(
    const BattleState& state, EntityId ownerId, const BattleEvent& triggerEvent)>;

struct RelicDefinition {
    RelicId id;
    std::string name;
    std::string description;
    std::vector<RelicTrigger> triggers;  // 至少一种触发时机，各时机至多登记一次。
    RelicEffectGenerator generateEffects;
};

// 注册表拥有静态定义。注册时传入定义值，查询失败时返回空 optional。
// 查得的只读引用在注册表被移动、赋值或销毁前有效。
class ContentRegistry {
public:
    // 各注册方法成功时返回 true。ID 为空、同类 ID 已注册、数值越界或必需回调为空时返回 false。
    // 遗物触发列表为空或有重复时也返回 false。注册失败保留原内容。
    bool registerCard(CardDefinition definition);

    // 注册时校验初始牌组及遗物列表的 ID 非空、初始遗物无重复，允许先注册角色。
    // startBattle 检查参战角色的这些引用是否都已注册。
    bool registerCharacter(CharacterDefinition definition);

    bool registerEnemy(EnemyDefinition definition);
    bool registerRelic(RelicDefinition definition);

    [[nodiscard]] std::optional<std::reference_wrapper<const CardDefinition>>
    findCard(const CardId& id) const;

    [[nodiscard]] std::optional<std::reference_wrapper<const CharacterDefinition>>
    findCharacter(const CharacterId& id) const;

    [[nodiscard]] std::optional<std::reference_wrapper<const EnemyDefinition>>
    findEnemy(const EnemyId& id) const;

    [[nodiscard]] std::optional<std::reference_wrapper<const RelicDefinition>>
    findRelic(const RelicId& id) const;

private:
    std::unordered_map<CardId, CardDefinition> cards;
    std::unordered_map<CharacterId, CharacterDefinition> characters;
    std::unordered_map<EnemyId, EnemyDefinition> enemies;
    std::unordered_map<RelicId, RelicDefinition> relics;
};

}  // namespace battle
