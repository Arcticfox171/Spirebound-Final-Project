# 功能演示与加分项

[返回首页](../README.md) · [操作手册](PlayGuide.md) · [项目文档](ProjectDoc.md) · [联机实测记录](NetworkTests.md)

## 扩展功能

| 功能 | 如何复现 | 可以观察到什么 |
|---|---|---|
| 随机路线与种子复盘 | 在单机选角界面输入 `671642`，记下入口、路线和事件，再用相同角色和种子开局 | 两次地图一致。沿相同路线执行相同操作，可复现手牌和奖励 |
| 营地锻造 | 在营地把一张「打击」升级，再进入下一场战斗查看牌堆 | 升级的副本基础伤害变为 9，其他「打击」仍为 6 |
| 同种竞逐 | 两人选同一角色，进入相同地图，一人先完成第一场战斗 | 两边的进度和积分更新，另一人可以继续自己的回合 |
| 等待与接管 | 合作时一方结束回合，另一方保留行动权且不操作 | 等待 45 秒出现提醒，60 秒后等待方可接管、让队友退场、继续等待或离开 |
| 断线重连 | 客机离开，房主接管并代打一张牌。客机用原设备申请重连，房主同意 | 客机重新控制原角色，刚消耗的牌和能量不会返还 |
| 合作战报 | 合作完成一场战斗，对照两端的战报 | 双方的角色统计一致，中毒伤害只计入团队一次 |

### 同种竞逐如何计分

房主按地图连线检查节点可达性，并按玩家分别记录当前战斗。重复上报已经结算的节点不会得到第二份分数。得分由路线、无伤和速胜奖励、首领胜利和通关余血组成。使用升降梯的 190 分补偿只在击败首领后计入。详见[计分表](PlayGuide.md#同种竞逐)。

[路线校验与计分](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/race/SeedRace.cpp#L37-L136) · [非法路线和重复上报](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/seed_race_tests.cpp#L144-L164) · [128 个种子的路线遍历](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/seed_race_tests.cpp#L224-L260)

### 角色接管与战报

![房主同意重连后，两人重新操作自己的角色。](插图/rejoin-both-back.png)

房主接管后，控制角色的人会变，伤害、格挡、失血、治疗和出牌次数仍按原角色统计。战报中的失血按实际扣血计算。

![另一场合作战斗结束后，两个客户端显示同一份战报。](插图/normal-report.png)

这场战斗打了 4 回合。铁甲战士造成 65 点直接伤害，静默猎手造成 55 点，中毒伤害为 0，总计 120 点，与守护者的初始生命一致。

[战报计算](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/ui/battle/LanBattleSession.cpp#L35-L67) · [伤害与生命核对](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/lan_battle_tests.cpp#L80-L114)

## 基础规则演示

### 一局内触发两件遗物

静默猎手自带「蛇之戒指」，首回合额外抽两张牌。在祭坛取得「手里剑」后，同一回合每打出三张攻击牌还会获得 1 点力量。以下路线已用游戏的冒险和战斗模块验证。

1. 选择静默猎手，输入种子 **100001**。第一层进下方的「孢子林径」，对手是真菌兽。
2. 第一回合打「打击、中和」，第二回合打三张「打击」，第三回合打「打击、中和」。每轮只出列出的牌，战斗尚未结束时点「结束回合」。
3. 战后点击「跳过卡牌」，保留原牌组。第二层进入「埋灰密室」，在赤烬祭坛支付 8 点生命，装备手里剑。
4. 第三层进入「铁甲巢穴」。开局应有 7 张手牌，连续打出 3 张「打击」后，力量从 0 变为 1。

[遗物定义与触发条件](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/content/Relic.cpp) · [同一时机多件遗物的结算测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/battle_engine_v2_tests.cpp#L1422)

### 中毒如何改变首领的行动预告

守护者剩 65 点生命、身上有 5 层中毒时，玩家回合内就能看到狂暴阶段的首次攻击预告为 12 点。轮到守护者后，毒伤才把生命降到 60 点，触发阶段变化并增加 6 点格挡。预告期间不会提前扣血或消耗中毒层数。

[首领行为](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/content/Enemy.cpp#L78-L97) · [中毒与预告更新测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/battle_engine_v2_tests.cpp#L1058-L1092)

## 测试和平台

Windows 与 Linux 的 Release 构建都通过了 6 组独立测试。还在同一台电脑上用 Windows 和 WSL 2 互换房主、客机完成跨系统联调。详细范围和限制见[测试记录](NetworkTests.md)。

[测试命令](../README.md#独立测试) · [随机数回滚测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/battle_engine_v2_tests.cpp#L1262-L1290) · [种子复盘测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/adventure_tests.cpp#L288-L388) · [营地锻造测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/adventure_tests.cpp#L436-L518)
