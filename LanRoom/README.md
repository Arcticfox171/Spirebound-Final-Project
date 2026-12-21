# 雾海引灯 · 联机测试版

**Windows 快速开始**　解压后双击 `build/FogLantern.exe`。在主菜单点「同机双窗联调」，左边是房主 P1，右边是队友 P2。两个窗口各按一次「准备」，再由 P1 点「开始战斗」。两边通过真实 TCP 回环连接，共用同一台电脑即可演练。窗口支持拉伸和最大化。

**两台设备**　两端运行同一版游戏。房主点击「创建房间」，队友点「加入房间」，直接键入房主使用的局域网 IPv4，按回车连接。若显示多个地址，用 `ipconfig` 核对当前 WLAN 或以太网。正常建房使用 TCP 39527，双窗模式自动分配临时端口。房主端和队友端分别准备后开战。联机直达首领，结算后房主点「一起返回房间」可保留连接并重新准备。主动退出或掉线后可以重新加入房间，战斗从头开始。

**出牌**　双方都是引灯人，蓝绿与紫色斗篷区分席位。只有一个角色，进房时自动选定。点击手牌自动指定敌人或自己。P1、P2 依次操作，结束行动后弃掉余牌，P2 结束时敌方行动。先用「墨潮」再出「回钩」能触发追光。任意一人生命归零则失败。按 Esc 关闭说明或退出当前航行。

**单人远航**　选择碎礁或萤海航道，对战锈潮蟹或浮光鳐。胜利后从三张新卡中选一张加入初始十张牌的牌组，恢复 8 点生命，上限 42。新卡在首领战首轮上手。单人首领生命为 78，合作为 148。

### 结算规则

- 每人每轮恢复 3 点能量，抽至 5 张。抽牌堆空时打乱弃牌堆继续抽，两堆皆空时停止。每张牌有独立实例编号。房主核对操作版本、席位、回合、卡牌、目标和费用后执行，拒绝时保持状态。
- 两件遗物同时装备。「潮汐扣」开战加 5 点护盾，结束行动时每剩 1 能量再加 2 点护盾。「墨晶瓶」在打出施毒牌后额外叠 1 层毒。伤害先于本次加毒，攻击已中毒的目标触发职业能力「追光」，伤害加 2。护盾先抵扣直接伤害。
- 行动阶段敌人意图随受伤更新。浮光鳐半血后伤害由 8 升至 12，首领半血后伤害增加 4。最后一名玩家结束后锁定所示意图，中毒绕过护盾按层数扣血并减 1 层，敌人死亡则直接胜利。存活时敌方清除旧盾、获得预告护盾、攻击玩家，随后清除玩家护盾。战斗记录可翻看最近 40 条事件。

### 源码和构建

两套图形入口共用 `game/Game.cpp` 的界面与交互、`game/Art.cpp` 的原创图形、`game/Voyage.cpp` 的规则以及 `src/` 的网络实现。房主运行战斗，发送各自可见的快照。临时对战引擎实现 `lan::Battle`，后续可换成组内适配器。连接协议的内容版本为 `fog-1`。旧命令行小样使用独立测试规则及版本。

**Windows 独立测试程序** 使用 Win32 与 GDI+，随包提供 x64 可执行文件。如需从源码重建，在 LanRoom 目录用 MSYS2 MinGW-w64 运行以下命令，同时执行战斗与双端测试。

```powershell
.\build-game.cmd test
.\build\FogLantern.exe
```

**Cocos2d-x 4.0 入口** 位于 `game/Cocos.cpp`，可供课程工程集成。以现有 Ubuntu / WSL2 环境为例，在 LanRoom 下执行以下命令。若系统缺少默认中文字体，可将 `FOG_FONT` 设置为可读的中文 TTF 路径。双窗快捷按钮由 Windows 测试程序提供，Cocos 版可分别启动两次，一端建房，另一端点「使用本机地址」连接。

```bash
cmake -S game -B build-cocos -DCOCOS2DX_ROOT_PATH="$HOME/sdk/cocos2d-x-4.0" -DCMAKE_BUILD_TYPE=Release
cmake --build build-cocos --target FogLantern -j 4
FOG_FONT=/mnt/c/Windows/Fonts/simhei.ttf ./build-cocos/bin/FogLantern/FogLantern
```

**联调记录**　Windows 版已完成编译、启动检查、单机分支与双人回环测试。Cocos 源文件已使用 4.0 头文件编译为目标文件，仍需在课程环境链接运行并在两台设备实测。保留本次 AI 辅助生成代码的对话与后续 Git 提交记录。课程完整版还需补足第二个角色与第三件遗物。

玩法参考：[灰机 Wiki 游戏机制](https://sts.huijiwiki.com/wiki/游戏机制)。课程图形入口使用外部 [Cocos2d-x 4.0](https://github.com/cocos2d/cocos2d-x/tree/cocos2d-x-4.0)（MIT），字体由运行环境提供。图形由程序绘制。

## 旧版命令行房间小样

用两个命令行进程演练一场双人合作战斗。房主维护房间和战斗，另一端发送操作。每次状态变化后，房主按席位生成两份视图并同步。联机库独立于 Cocos2d-x，`demo/` 里的战斗只用于测试网络。最终课程验收还要接入小组的战斗引擎和图形界面，在两台设备上打完一场。

## 先跑一局

Windows x64 解压后进入 `LanRoom`，在此目录打开两个 PowerShell 窗口。压缩包已附 `build/lan_demo.exe`。如果只拿到源码，先按下节构建。

**窗口一 · 房主 P1**

```powershell
.\build\lan_demo.exe host
```

出现 `ROOM waiting` 后，在**窗口二 · 队友 P2** 输入

```powershell
.\build\lan_demo.exe join 127.0.0.1
```

两端都出现 `ROOM lobby` 后，按表格从上到下操作。每行等两端都刷新后再输下一行。每条命令按回车发送。

| 步骤 | P1 窗口 | P2 窗口 | 核对点 |
|---|---|---|---|
| 1 | `pick A` | | 两端出现 P1=A/idle |
| 2 | | `pick B` | 两端出现 P2=B/idle |
| 3 | `ready` | | P1 变成 ready |
| 4 | | `ready` | 两人均为 ready |
| 5 | `start` | | 进入 playing。房主手牌 101、102，队友手牌 201、202 |
| 6 | | `play 202 enemy` | 故意抢先出牌。P2 收到 not_your_turn，敌人仍有 12 点血 |
| 7 | `play 102 enemy` | | 敌人剩 6 点血，双方能量为 0、2 |
| 8 | `end` | | 两端出现 turn=P2 |
| 9 | | `play 202 enemy` | 两端显示 finished 与 result=WIN |
| 10 | | `quit` | 房主回到 waiting，可以等新队友加入 |
| 11 | `quit` | | 关闭房间 |

可随时输入 `status` 查看本地快照，`help` 查看命令。开战前可用 `unready` 取消准备。两种测试角色共用一套演示规则，允许同选。换成另一个角色会取消本人准备。每人两张牌，分别消耗 1、2 点能量并造成 2、6 点伤害。P2 结束回合后，敌人对两人各造成 2 点伤害，手牌和能量恢复。双方连续三轮只输入 `end` 可验证失败结算。

## 双机操作

1. 两台电脑使用同一版本，接入允许设备互访的局域网。建议先用 Windows 原生程序作房主，打开房间后运行 `ipconfig`，在实际联网的 WLAN 或以太网适配器下找到 IPv4。
2. 例如房主地址为 `192.168.1.23`，另一台电脑输入 `.\build\lan_demo.exe join 192.168.1.23`。换成房主的实际地址。`127.0.0.1` 只用于本机测试。默认 TCP 端口为 `39527`，改端口时双方用同一个值，如 `host 41000` 和 `join 192.168.1.23 41000`。
3. 若出现 `listen_failed`，检查是否已开了房主进程或端口被占用。出现 `connect_failed` 或 `join_timeout`，核对地址、端口、Wi-Fi 客户端隔离和防火墙对所用网络的入站权限。若在 WSL2 中当房主，先核实当前网络模式下从另一台电脑能否连入。可先交换房主和客户端定位问题。
4. 双方确认房间版本号 `rev` 和公共战斗数据一致，手牌各自独立。再测一次开战时关闭客户端，房主应清除队友席位和准备状态。房主关闭后，客户端回到 offline，输入 `quit` 退出，再运行 join。断开后重新建房或加入即可开始新一局。

## 从源码构建

**Windows + MSYS2 MinGW-w64**。脚本优先使用 `C:\msys64\mingw64\bin`，也可使用 PATH 里的兼容 g++。脚本仅在自身进程中调整路径。

```powershell
.\build-windows.cmd
.\build\lan_protocol_test.exe
python tests\loopback.py build\lan_demo.exe
```

**Ubuntu / WSL2**。使用支持 C++17 的编译器、CMake 3.12 以上。Python 3.8 以上仅用于测试。建议在 Linux 文件系统里使用独立的构建目录。

```bash
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux -j 4
(cd build-linux && ctest --output-on-failure)
./build-linux/lan_demo host
# 另一个终端在同一目录执行
./build-linux/lan_demo join 127.0.0.1
```

自动测试使用系统临时分配的端口和本机回环地址。约 20 秒，包含等待握手超时和心跳超时的用例。若 CMake 检测到 Python，也可在构建目录执行 `ctest --output-on-failure`。运行自动测试时无需手动启动房主。

## 接上小组工程

| 文件 | 用途 |
|---|---|
| `include/lan/Session.h` | 提供给界面和战斗适配器的公开接口。先看这里 |
| `src/Session.cpp` | 房间状态机、握手、命令校验、按席位发快照、掉线处理 |
| `src/Tcp.h`、`src/Tcp.cpp` | Windows Winsock 与 Linux socket，非阻塞连接、分帧和发送缓冲 |
| `demo/PracticeBattle.*`、`demo/main.cpp` | 可替换的测试战斗与命令行入口 |
| `tests/loopback.py` | 多进程回环测试，另用原始 TCP 客户端模拟分包、旧指令和静默掉线 |

将源码目录放入小组仓库。在定义游戏可执行目标后添加以下两行，替换实际相对路径和目标名。作为子目录引入时只构建 `lan_room`。

```cmake
add_subdirectory(LanRoom)
target_link_libraries(YourGame PRIVATE lan_room)
```

若原工程对同一个目标已使用无关键字的 `target_link_libraries`，沿用其形式，去掉上面的 `PRIVATE`。

- **界面**。由跨场景的联机会话对象持有 `lan::Session`。在游戏线程的每帧更新里调用 `poll()`，比较 `state().phase` 和 `state().revision` 决定是否刷新，另读 `takeNotice()` 取出最后一条未读提示。切换场景时继续轮询。生命周期结束调用 `leave()`。获取的快照引用会随会话变化，跨帧保存时按值复制。
- **按钮**。建房调用 `host(port, battle)`，加入调用 `join(ip, port)`。其他操作为 `selectCharacter(id)`、`setReady(bool)`、房主的 `startBattle()` 和双方的 `act(command)`。加入为异步操作，进入 lobby 才表示成功。客户端方法返回 true 只确认请求已排队，等房主快照刷新界面。操作被拒绝时单独显示提示。
- **战斗引擎**。房主目标需要包含 `Classes/` 并链接小组战斗引擎实现。使用 `lan/BattleEngineAdapter.h` 中的 `lan::BattleEngineAdapter`，传入内容注册表和 `BattleAdapterOptions`。已对齐 V2 接口（新增 7 项状态、`activePowers`、`attacksPlayedThisTurn`、`estimatedDamageByTarget`、`phaseIndex` 及 25 类事件）。用 `buildConfig` 回调按房主、队友顺序构造配置，可调用 `makeDefaultCoopConfig`。适配器要在房主会话期间保持有效，每次开战都会创建新引擎。种子 0 默认固定，仅在明确需要时设置 `randomizeZeroSeed = true`。
- **战斗界面**。正式接口使用 `lan/BattleProtocol.h`（协议版本 `v = 2`，事件类型与状态类型采用显式字符串名，不依赖 `variant` 下标）。从 `state().battleView` 调用 `lan::battle_wire::decodeView`，客户端可直接通过 `lan::toBattleState`、`lan::toBattleEvents`、`lan::toWireCommand` 与 `lan::battleErrorFromCode` 对接 `ui::IBattleSession` / `BattleScene`。己方抽牌堆按 `(definitionId, id)` 排序后下发以支持抽牌堆查看弹窗且不泄露洗牌顺序；队友默认只显示手牌与抽牌堆数量，队友 `CardDrawn` 事件自动脱敏。房间版本用于提交操作，战斗版本只用于战斗展示。正式接口、命令行样例和雾海引灯各用独立内容版本，后两者仍使用各自的演示规则。
- **共同回合**。适配器以当前玩家回合号作为 `actionEpoch()`。两端同一回合发出的操作可以依次交给引擎校验。跨回合、跨局或超前版本返回 `stale_action`。默认返回 0 的轮流行动游戏仍要求版本完全一致。
- **内容**。用小组稳定角色 ID 列表和内容版本初始化 `lan::Config`。演示值见 `demo/PracticeBattle.h`。ID、版本、错误码使用 1 至 48 位英数字、下划线、点或短横线，单独的短横线保留给空角色。配置和协议发生不兼容变更时更新版本。

## 协议与边界

首版采用 TCP，每条消息以 LF 结束。房间使用固定字段文本，战斗动作和每位玩家的视图是独立的单行载荷，可以放紧凑 JSON。载荷中禁止原始换行、回车和 NUL，最多 65280 字节。网络层不依赖第三方 JSON 库。

战斗视图超出上限时，编码器优先移除最早的事件，保留最新事件序号和完整状态。若必需状态仍放不下，或任一席位生成了无效视图，当前战斗中止。连接正常时双方会收到 `invalid_battle_view` 并回到房间，保留角色、清除准备状态。修正配置后可以重新准备开战。

| 方向 | 示例 | 语义 |
|---|---|---|
| 客户端 → 房主 | `JOIN 1 practice-1` | 核对协议版本与内容版本 |
| 客户端 → 房主 | `PICK B`、`READY 1`、`READY 0` | 只改变客户端自己的席位 |
| 房主 → 客户端 | `STATE 6 lobby A 1 B 1` | 版本、阶段、两人的角色与准备标记。战斗和结算时末尾追加接收者的专属视图 |
| 客户端 → 房主 | `ACT 9 play 202 enemy` | 9 是操作所依据的快照版本。过期时返回 stale_action |
| 房主 → 客户端 | `ERR low_energy` | 反馈非法操作，不推进版本 |
| 双向 | `PING` | 已入房后每 2 秒发送，12 秒无有效通信则清理。连接和握手限时 5 秒 |

房主直接在本机触发开战。正常离开通过关闭 TCP 连接表示。每次 poll 最多处理 16 条消息，单条上限 64 KiB，发送队列上限 256 KiB。游戏线程定期调用非阻塞 socket 接口，命令行演示单独开线程等待键盘输入。房间状态和引擎操作集中在同一线程。

## 验收记录

- [ ] 两台设备、系统、游戏提交版本、房主 IPv4 和端口已记录。
- [ ] 两端完成加入、选角、准备、开战、合法出牌、拒绝非法操作和结算。
- [ ] 房主退出、客户端掉线、重新建房或加入有明确反馈。
- [ ] 接入正式战斗和图形界面后，在游戏 README 写明联机准备、操作与验证步骤。

本目录的 C++ 源码、演示、构建脚本及测试由 AI 辅助生成。按课程要求保存本次相关对话，在最终文档按实际采用的文件注明使用范围，并保留个人开发、联调和修订的 Git 记录。
