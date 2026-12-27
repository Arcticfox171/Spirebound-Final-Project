# Spirebound · 联机卡组构筑冒险

[项目文档](docs/ProjectDoc.md) · [答辩 PPT](docs/Spirebound.pptx) · [加分项与演示步骤](docs/BonusPoints.md) · [操作手册](docs/PlayGuide.md) · [目录与代码结构](#代码结构) · [构建与测试](#构建与测试)

《Spirebound》是用 **C++17 和 Cocos2d-x 4.0** 开发的回合制卡牌游戏，对应《程序设计范式》期末项目选题三。玩家从铁甲战士和静默猎手中选择一名角色，在「灰烬尖塔」沿分支路线战斗、选牌、锻造和收集遗物，最终挑战守护者。

除了单机冒险，两名玩家还可以联手挑战同一个首领，或用同一个种子分别闯关、比较得分。

![双人合作实测。左侧铁甲战士打出一张打击，右侧静默猎手已结束回合。](docs/插图/after-played.png)

左侧玩家打出「打击」后，能量从 3 降到 2，右侧玩家仍有 3 点能量。两边的守护者都剩 **114 / 120** 点生命。双方看得到彼此的状态，正常双人操作时各自只能看到自己的手牌。

## 快速开始

**Windows 运行包**　拿到试玩包后，完整解压 ZIP 文件，双击 `Spirebound.exe`。保留同目录下的 DLL、`Resources` 和 `Licenses`。运行无需 WSL 或开发工具。只有源码时，见[构建与测试](#构建与测试)。

| 主菜单入口 | 玩法 | 结算 |
|---|---|---|
| 开始游戏（单机冒险） | 沿六层地图选路，战后获得的卡牌会带入下一战 | 通关或阵亡后查看牌组和遗物，可用同一种子复盘 |
| 双人联机合作 | 两人各用自己的角色、手牌和能量，共同挑战一场守护者战斗 | 对比伤害、格挡、失血、治疗和出牌次数，可返回房间再战 |
| 同种竞逐 | 两人选择同一角色，在相同地图上各自闯关，无需等待对方 | 双方完成后按路线、战斗表现、通关和余血计分，同分为平局 |

想快速体验战后选牌，可以从第一层下方标有「通往升降梯」的入口出发。首战胜利后选一张新牌，乘升降梯直达首领，再打开牌堆确认新牌已加入。

### 操作说明

| 操作 | 方法 |
|---|---|
| 出牌 | 把单体攻击牌拖到敌人身上，或先点牌再点目标。无指定目标的牌拖到战场上方松开 |
| 取消选牌 | 鼠标右键或 Esc |
| 查看战况 | 悬停查看卡牌与状态，点击「显示日志」查看结算顺序，点击牌堆查看其中的牌 |
| 结束回合 | 点击「结束回合」。合作时，所有在场且存活的玩家结束回合后敌人才行动 |
| 复盘 | 选角时输入种子，或在结算页选择「同种子复盘」 |

### 局域网联机

1. 两台电脑运行同一版本，连入可互访的局域网，选择相同的联机模式。合作与竞逐建房、加入均默认使用 TCP `39527`，同一台电脑一次只建一个房间。
2. 房主创建房间后，把对应网络标签旁的 IPv4 地址发给队友。同一热点选 `Wi-Fi`，有线网络选 `Ethernet`。队友只输入数字和点，按回车加入。同机双窗口测试可填 `127.0.0.1`。
3. 各自选角并准备，房主开始游戏。合作允许不同角色，竞逐要求双方选择同一角色。

常规局域网联机无需按 F2。仅在排查竞逐连接时，双方可在建房、加入前各按一次 F2 切到备用端口 `39528`，再按一次恢复默认。两端标题显示的端口须一致。

合作中客机掉线，房主可以让队友暂时退场或接管角色。客机用原设备申请重连，房主同意后交还控制权。房主离开会中止合作。竞逐在最终比分确认前断线，留下的玩家转入单人结算。详见[等待、重连和连接排查](docs/PlayGuide.md#局域网双人合作)。

## 代码结构

| 目录 | 内容 |
|---|---|
| [Classes/](Classes/) | [战斗引擎](Classes/battle/)、[卡牌与角色](Classes/content/)、[冒险进度](Classes/adventure/)、[竞逐规则](Classes/race/)和[游戏界面](Classes/ui/) |
| [LanRoom/](LanRoom/) | TCP 通信、房间状态、联机协议和[协议测试](LanRoom/tests/) |
| [Resources/](Resources/) | 游戏图片、中文字体和字体许可 |
| [proj.win32/](proj.win32/) 和 [proj.linux/](proj.linux/) | Windows 和 Linux 的程序入口 |
| [tests/](tests/) | 不依赖图形引擎的测试工程，涵盖单机、合作和竞逐 |
| [docs/](docs/) | 项目报告、答辩幻灯片、操作手册、测试记录和插图 |


单机和合作共用一个战斗界面。`BattleScene` 通过 [`IBattleSession`](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/ui/battle/IBattleSession.h#L51-L95) 提交操作。单机直接调用本地引擎，合作由房主统一结算，再分别返回两名玩家可见的状态。

![从选牌到战斗日志。单机由 LocalBattleSession 调用引擎，合作由 LanBattleSession 向房主提交操作。](docs/插图/session-flow.png)

| 模块 | 关键类与设计 | 代表性改动 |
|---|---|---|
| 战斗引擎 | [`BattleEngine`](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/battle/BattleEngine.cpp#L930-L978) 按卡牌实例检查归属、能量和目标，校验通过后才修改状态 | ezrablake2006 · [#11](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/11) |
| 角色与战斗内容 | [`Enemy` 的三个派生类](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/content/Enemy.cpp#L56-L97) 各自决定下一步行动。守护者跨过半血线时切换招式并获得格挡 | Arcticfox171 · [#6](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/6) [#10](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/10) |
| 冒险与界面 | [`AdventureRun`](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/adventure/AdventureRun.cpp#L636-L722) 保存本局生命、牌组和遗物。进入下一场战斗时重新构造 `BattleConfig` | SD95-Mouller · [#12](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/12) [#14](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/14) |
| 联机与竞逐 | [`lan::Session`](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/LanRoom/include/lan/Session.h#L39-L77) 负责 TCP 房间。合作的 `CoopMatch` 和竞逐的 `race::Referee` 分别实现 `lan::Battle` 接口 | muji2007 · [#9](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/9) [#15](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/15) |

战斗引擎采用 PImpl，用 `std::unique_ptr<Impl>` 管理本场状态、随机数生成器和事件日志。内容模块通过 [ContentRegistry](Classes/battle/ContentRegistry.h) 注册回调。以「双重打击」为例，回调生成两段伤害，引擎逐段结算，出牌次数只增加一次。

**两人同时出牌，后到的指令还有效吗？** 假设双方都看到版本 40，房主先出牌后更新到 41。如果仍在同一玩家回合，房主会按当前手牌、能量和目标重新校验客机的操作。进入下一回合后，旧指令会被拒绝。[版本判断](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/LanRoom/src/Session.cpp#L177-L219) · [并发出牌测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/LanRoom/tests/protocol_test.cpp#L338-L371)

## 功能演示

### 同种竞逐

![两端使用相同的种子 671642，第一章入口、节点和连线相同。](docs/插图/race-fight.png)

两位玩家都从种子 `671642` 生成的地图出发。房主用同一张地图校验两人的路线，分别记录进度，防止一个节点重复计分。[计分与路线校验](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/race/SeedRace.cpp#L37-L136)

### 断线重连

![左侧房主收到重连请求，右侧客机等待批准。](docs/插图/rejoin-both-ask.png)

房主批准后，客机接着当前进度操作。接管期间打出的牌和消耗的能量都保留。临时退场的角色如果跨回合归队，要等下一轮才能行动。[恢复状态](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Classes/ui/battle/LanBattleSession.cpp#L98-L125) · [重连测试](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/tests/lan_battle_tests.cpp#L345-L453)

[查看种子 100001 的双遗物联动、卡牌锻造、首领意图与合作战报](docs/BonusPoints.md)

## 构建与测试

完整游戏需要 **CMake 3.16 及以上、C++17 编译器、Python 3** 和已备齐第三方依赖的 [Cocos2d-x 4.0 SDK](https://github.com/cocos2d/cocos2d-x/tree/v4)。Python 用于同步资源。各段命令均从仓库根目录开始执行。

### Windows

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载及 Windows SDK，使用 Win32 目标。将引擎放入 `.cache/cocos2d-x-v4/`，或设置 `COCOS2DX_ROOT` 指向 SDK 根目录。使用 CMake 4.x 时保留兼容参数。

```powershell
cmake -S . -B build/app -A Win32 "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DPYTHON_COMMAND=$((Get-Command python.exe).Source)"
cmake --build build/app --config Release --target Spirebound --parallel
.\build\app\bin\Spirebound\Release\Spirebound.exe
```

### Linux

在 Ubuntu 中准备 GCC、Python 3 和引擎所需的图形、音频开发依赖。以下命令假设 SDK 位于 `~/sdk/cocos2d-x-4.0`。启动图形程序需要桌面显示环境。

```bash
cmake -S . -B build/app-linux -DCMAKE_BUILD_TYPE=Release \
  -DCOCOS2DX_ROOT_PATH="$HOME/sdk/cocos2d-x-4.0" \
  -DPYTHON_COMMAND="$(command -v python3)"
cmake --build build/app-linux --target Spirebound -j 4
cd build/app-linux/bin/Spirebound
./Spirebound
```

### 独立测试

六组测试覆盖战斗引擎、战斗展示、单机冒险、TCP 协议、双人合作和同种竞逐。无需安装 Cocos2d-x。Windows 与 Linux 的 Release 构建均通过 6 组测试。[查看联机测试环境和结果](docs/NetworkTests.md)

```powershell
cmake -S tests -B build/tests -A Win32
cmake --build build/tests --config Release
cmake -E chdir build/tests ctest -C Release --output-on-failure
```

```bash
cmake -S tests -B build/tests-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build/tests-linux -j 4
cmake -E chdir build/tests-linux ctest --output-on-failure
```

## 开发记录

| 日期 | 主要改动 |
|---|---|
| 2026-12-19 至 20 | 确定战斗接口，接入角色与卡牌、单机冒险和 Cocos2d-x 场景。[#1](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/1) [#3](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/3) [#4](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/4) [#5](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/5) |
| 2026-12-21 | 接入新版引擎，统一内容注册和战斗界面。[#10](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/10) [#11](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/11) [#12](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/12) |
| 2026-12-22 | 合入局域网合作、随机路线、拖牌、同种竞逐、断线重连和战报。[#9](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/9) [#14](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/14) [#15](https://github.com/Arcticfox171/Spirebound-Final-Project/pull/15) |

## 参考与依赖

玩法参考《杀戮尖塔》。Cocos2d-x 采用 MIT 许可。中文字体使用文泉驿微米黑，许可与字体例外见 [字体声明](https://github.com/Arcticfox171/Spirebound-Final-Project/blob/9b558afad805a438481a10f4fcce85fbe1048d3f/Resources/fonts/LICENSE-wqy-microhei.txt)。Windows 运行包在 `Licenses/` 中附有引擎和相关组件的许可文件。
