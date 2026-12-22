#pragma once

#include "BattleCommand.h"
#include "BattleConfig.h"
#include "BattleEvent.h"
#include "BattleResult.h"
#include "BattleState.h"
#include "ContentRegistry.h"

#include <memory>
#include <vector>

namespace battle {

// 第二版接口审查稿。单人和双人共用同一结算流程，调用方负责串行提交操作、网络传输和序列化。
// 引擎维护单场状态、随机数与日志。同版本引擎和内容在相同配置、种子及操作序列下应可复现。
// 洗牌和随机弃牌共用本场随机数流。所有自动步骤（含转阶段、胜利遗物）都属于发起它们的
// startBattle 或 execute 事务。失败时状态、随机数和日志等一起回滚，不向外发布中间事件。
//
// 状态数值建议（待小组确认）
// 力量、敏捷、金属化和毒雾按点数相加，本场持续有效。壁垒重复获得时仍只保留一份开关。
// 虚弱与易伤累加剩余回合数，不叠加强度。持有者自身回合结束时各减一，最低为零。
// 攻击牌和敌人行动的每段正值 Damage 先加来源力量，再按比例修正，最后扣格挡。
// 建议初始比例为 100%，来源虚弱减 25 个百分点，目标易伤加 25 个百分点，合并后向下取整。
// LoseHp 和中毒不受上述修正。敏捷只修正持有者通过出牌直接给自己施加的正值 GainBlock。
// 比例计算前扩宽中间值，最终数值或计数溢出按 InvalidContent 处理。
//
// 回合开始（新增状态的相对顺序待确认）
// 每轮共同玩家阶段先按配置顺序重置所有玩家的 turnEnded 和攻击牌计数，再依次处理存活玩家。
// 每个单位自身回合先记录 TurnStarted，壁垒生效时保留全部格挡，否则按 blockRetainPercent
// 保留并向下取整，有实际减少时记录 BlockLost。随后按中毒层数无视格挡扣血并减一层毒。
// 仍存活的玩家重置为基础能量，按敌人配置顺序结算毒雾，第 1 回合再触发 OpeningTurn，
// 最后执行基础抽牌。所有抽牌遵守手牌上限，仅在抽牌堆空时洗回弃牌堆，两堆都空时停止。
//
// 战斗继续时，在每个玩家阶段的开始步骤结束后，以及每次成功玩家操作的直接结算（含遗物）结束后，
// 按配置顺序刷新存活敌人的意图。敌方阶段依配置顺序处理，完成自身回合开始步骤且仍存活的敌人
// 在行动前重新计算意图，此时可以读取前序行动后的状态。预告更新事件先于对应的行动事件，
// 行动结算后记入历史。敌人死亡或完成本轮行动时清除待执行意图。实际扣血引发的阶段转换
// 由 EnemyDefinition 的可选回调决定，按段处理，追加的格挡可抵挡后续命中。
// 每次刷新意图时，引擎对每个目标重算 estimatedDamageByTarget，沿用实际攻击的状态修正规则。
// UI 和网络可直接读取快照、EnemyIntentChanged 和 EnemyAction 中的预估值。
//
// 遗物与终局
// 开战和胜利按配置顺序处理所有存活玩家。首回合、出牌和结束回合只处理对应存活玩家。
// 各自按持有顺序结算，每件遗物对同一原始事件至多触发一次。
// 每张牌归位后、每次敌人行动后、每件非 Victory 遗物结算后及回合开始中毒后检查胜负。
// 全部玩家死亡优先判负，否则全部敌人死亡判胜。确定 outcome 后停止常规流程并清除待行动意图。
// 仅胜利时记录一次 VictoryDecided，随后结算 Victory 遗物，期间不重复判定胜负。
// 此时仅允许对存活玩家施加 Heal，其他效果或目标均按 InvalidContent 回滚整次操作。
// 最后设为 Finished，记录唯一的 BattleEnded。胜利快照已含遗物回复，结算出错则整批回滚。
class BattleEngine {
public:
    // 接收注册表副本或转移其所有权，作为本场固定的内容定义。
    explicit BattleEngine(ContentRegistry content);
    ~BattleEngine();

    BattleEngine(const BattleEngine&) = delete;
    BattleEngine& operator=(const BattleEngine&) = delete;

    // 校验本场配置及引用，其中包括参战角色定义的初始牌组和初始遗物引用。
    // 配置数值或结构有误时返回 InvalidConfig，引用缺失或内容结算出错时返回 InvalidContent。
    // 使用 PlayerSetup 的实际生命值、牌组和遗物，空牌组及空遗物列表直接生效。
    // EntityId 从 1 起，先按配置顺序分配玩家，再按配置顺序分配敌人。
    // CardInstanceId 另从 1 起，按玩家顺序和各自牌组顺序在洗牌前分配，单场内唯一。
    // 成功时设置 revision 为 1，开始第 1 回合，依次记录开战、按玩家配置顺序洗牌、
    // 结算开战遗物及执行存活玩家的回合开始步骤。
    // 开战成功后该实例即绑定本场战斗。失败遵循 BattleResult 的契约，可用修正后的配置重试。
    [[nodiscard]] BattleResult startBattle(const BattleConfig& config);

    // 仅检查玩家操作的前置条件，只读取当前状态和静态定义，不调用内容回调。
    // 通过校验只表示可尝试结算，实际执行仍可能因内容错误而失败。
    [[nodiscard]] ValidationResult validate(const BattleCommand& command) const;

    // 玩家操作的统一入口。非法操作返回对应错误，内容回调业务失败或产生无效效果、意图时
    // 返回 InvalidContent。完成全部结算并备妥结果后一次提交，失败遵循 BattleResult 的契约。
    // 每次成功操作只增加一次 revision，包括自动结算敌方阶段和下一回合。整批事件共用该 revision。
    //
    // 出牌先扣能量、移出手牌并记录 CardPlayed。仅 Attack 使出牌者的攻击牌计数加一，
    // 再调用卡牌回调并依次结算效果。期间正在打出的实例不参与抽牌、弃牌和洗牌。
    // Power 进入 activePowers 并记录 PowerActivated。其余按 exhaust 进入消耗堆或弃牌堆。
    // 战斗继续时才结算出牌遗物。打出致胜牌也要完成计数、效果和卡牌归位。
    //
    // EndTurn 锁定该玩家本阶段操作并记录 TurnEnded。建议先结算结束回合遗物，再结算
    // 金属化，最后衰减虚弱和易伤。敌人行动结束时同样处理存活者的回合末状态。
    // 回合结束遗物抽到的牌仍进入本轮手牌。攻击牌计数保留到下一轮共同玩家阶段开始。
    // 每次操作后只检查存活玩家的结束标志。全部存活玩家均结束时，统一弃置其剩余手牌，
    // 再自动结算敌方阶段。战斗继续时推进到下一回合的共同玩家阶段。
    [[nodiscard]] BattleResult execute(const BattleCommand& command);

    // 仅供合作房主在队友退场时调用。保留实体编号，移出行动、目标及遗物结算。
    [[nodiscard]] BattleResult withdrawPlayer(EntityId playerId);
    // 仅恢复暂时退场的同一角色，阵亡玩家不能通过重连复活。
    [[nodiscard]] BattleResult returnPlayer(EntityId playerId);

    // 借用引擎内的状态或日志。开战前返回默认状态及空日志。
    // 引用及其派生的迭代器仅保证有效到下次成功写入或引擎销毁。
    [[nodiscard]] const BattleState& getState() const noexcept;
    [[nodiscard]] const std::vector<BattleEvent>& getLog() const noexcept;

    // 返回用于显示和同步的独立状态值。调用方可复制、跨线程传递或序列化该值。
    // 恢复引擎还需要内部随机数状态等数据。
    [[nodiscard]] BattleState getSnapshot() const;

    // 只读定义供 UI 查询名称和描述。引用有效至引擎销毁。
    [[nodiscard]] const ContentRegistry& getContent() const noexcept;

    // 战斗进入终局后返回 true，可通过状态的 outcome 查询胜负。
    [[nodiscard]] bool isFinished() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}  // namespace battle
