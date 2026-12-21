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

// 普通牌与升级牌分别用独立 CardId 注册。引擎不解析 ID 后缀，也不处理冒险中的升级。
struct CardDefinition {
    CardId id;
    std::string name;
    std::string description;
    CardType type = CardType::Skill;
    int cost = 0;  // 固定且非负的能量费用。
    TargetType targetType = TargetType::None;
    bool exhaust = false;  // 攻击牌和技能牌为 true 时打出后消耗。能力牌进入独立能力区。
    // 扣费、移出手牌并记录 CardPlayed 后，仅攻击牌使出牌者的计数加一，然后调用此回调。
    // targetId 已按 TargetType 解析。允许返回空列表。
    // 可读取当前格挡、中毒等数值，按结算顺序返回基础效果，不预加力量等通用修正。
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
// 攻击的 amount 只填单段基础伤害。estimatedDamageByTarget 由引擎重算，忽略回调填入的值。
using EnemyIntentGenerator = std::function<EnemyIntent(
    const BattleState& state, const EnemyState& enemy)>;

// 根据行动前最终确定的意图返回有序效果，此时尚未记录本次行动的历史。
// 实际攻击目标须与 targetIds 一致。若提供 amount，对应效果的基础数值须与预告一致。
// 状态修正和格挡吸收由引擎负责。回调不得将预估伤害填入 Damage::amount，以免重复修正。
using EnemyEffectGenerator = std::function<std::vector<BattleEffect>(
    const BattleState& state, const EnemyState& enemy, const EnemyIntent& intent)>;

// 转阶段方案待审。内容决定阈值与追加效果，引擎按敌人实例保存阶段，不识别具体敌人 ID。
struct EnemyPhaseTransition {
    int nextPhase = 0;  // 须大于当前 phaseIndex，防止重复进入同一阶段。
    std::vector<BattleEffect> effects;  // 切换后立即顺序结算，允许为空。
};

// 建议每段实际扣血后且敌人仍存活时调用一次（含直接失血和中毒），在下一段效果前完成。
// previousHp 为本段扣血前的生命值，enemy.unit.hp 为扣血后的值。可结合 phaseIndex 判断首次跨线。
// 空回调或返回 nullopt 表示不切换。阶段未递增的转换按 InvalidContent 回滚。
// 切换时先写入阶段并记录 EnemyPhaseChanged，再结算追加效果。
// 追加效果不递归触发转阶段检查。意图预测不调用此回调，转换本身不计入行动历史。
using EnemyPhaseGenerator = std::function<std::optional<EnemyPhaseTransition>(
    const BattleState& state, const EnemyState& enemy, int previousHp)>;

struct EnemyDefinition {
    EnemyId id;
    std::string name;
    int maxHp = 0;  // 必填，取正值。
    // 初始化、成功玩家操作后和实际行动前均可调用。actionId 须非空，待机也可有独立 ID。
    // targetIds 中的单位须在场且存活，显式提供的 amount 须为非负数。
    EnemyIntentGenerator generateIntent;
    EnemyEffectGenerator generateEffects;
    EnemyPhaseGenerator checkPhaseTransition = {};  // 可选，留空表示没有转阶段机制。
};

enum class RelicTrigger {
    BattleStarted,  // 洗牌后、首回合开始步骤前，原始事件为 BattleStarted。
    CardPlayed,     // 出牌效果和卡牌去向结算后，原始事件为 CardPlayed。
    TurnEnded,      // 玩家 EndTurn 产生的原始 TurnEnded。
    OpeningTurn,    // 首回合持有者格挡与能量重置后、基础抽牌前，复用该玩家的 TurnStarted。
    Victory         // 判胜后、BattleEnded 前，以 VictoryDecided 为原始事件。
};

// 每件遗物读取轮到自己时的状态和原始触发事件，返回空列表表示跳过本次触发。
// 有效果时先记录 RelicTriggered，triggerSequence 指向上表对应的原始事件，再结算效果。
// 每轮共同玩家阶段开始时先统一清零各玩家的 attacksPlayedThisTurn，结束回合时不清零。
// CardPlayed 时读持有者的累计值（含本张攻击牌），具体触发条件由遗物定义判断。
// OpeningTurn 每名存活持有者仅在第 1 回合触发一次，额外抽牌立即执行，受同一手牌上限约束。
// Victory 按存活玩家配置顺序、各自遗物持有顺序结算一次，期间不重新判胜。
// 该时机仅可返回空列表或以存活玩家为目标的 Heal 列表。包含 Damage、LoseHp 等其他效果
// 或不符合条件的目标时，引擎以 InvalidContent 回滚整次操作。
// 遗物效果不递归触发同一时机。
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
    // 遗物触发列表为空、包含未知或重复时机时也返回 false。注册失败保留原内容。
    // 建议拒绝 Power 与 exhaust 同时设置的定义，避免两种去向冲突。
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
