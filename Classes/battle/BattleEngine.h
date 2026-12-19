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

// 单场战斗的状态、随机数与日志由引擎维护。调用方负责串行访问和提交操作，以及网络传输和 JSON 序列化。
// 初始配置、种子与操作序列相同，且引擎实现及内容版本相同时，结算应可复现。
//
// 对应单位自身回合开始时，先按 blockRetainPercent 保留格挡并向下取整。
// 实现比例计算时应在乘法前扩宽中间值，避免整数溢出。有实际减少时记录 BlockLost。
// 随后结算无视格挡的中毒生命损失并减少一层。
// 存活玩家随后重置能量并抽牌。抽牌堆为空时洗回弃牌堆，两堆都空时停止。
//
// 战斗继续时，在每个玩家阶段的开始步骤结束后，以及每次成功玩家操作的直接结算（含遗物）结束后，
// 按配置顺序刷新存活敌人的意图。敌方阶段依配置顺序处理，完成自身回合开始步骤且仍存活的敌人
// 在行动前重新计算意图，此时可以读取前序行动后的状态。预告更新事件先于对应的行动事件，
// 行动结算后记入历史。敌人死亡或完成本轮行动时清除待执行意图。
//
// 遗物只响应开战、出牌和玩家结束回合的原始事件。开战按玩家配置顺序处理，
// 出牌及玩家结束回合只处理操作玩家。按持有顺序结算存活玩家的遗物，每件对同一原始事件至多触发一次。
// 每批效果与回合开始中毒完成后检查终局。全部玩家死亡判负，否则全部敌人死亡判胜。
// 进入终局后清除待行动意图，记录 BattleEnded，停止后续触发和行动。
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
    // 出牌顺序为扣能量、移出手牌、记录出牌、结算卡牌效果、移入弃牌堆或消耗牌堆，
    // 战斗继续时结算出牌遗物。EndTurn 禁止该玩家在当前阶段继续出牌，再结算其回合结束遗物。
    // 回合结束遗物抽到的牌进入本轮手牌。目标玩家下次开始回合时，当前能量重置为基础能量。
    // 每次操作后只检查存活玩家的结束标志。全部存活玩家均结束时，统一弃置其剩余手牌，
    // 再自动结算敌方阶段。战斗继续时推进到下一回合的共同玩家阶段。
    [[nodiscard]] BattleResult execute(const BattleCommand& command);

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
