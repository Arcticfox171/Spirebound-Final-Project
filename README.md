# Spirebound-Final-Project

程序设计范式期末小组项目 —— 基于 C++17 与 Cocos2d-x v4 的联机卡组构筑冒险游戏（参考《杀戮尖塔》）。

## 目录结构

- `CMakeLists.txt`：统一构建配置（Cocos2d-x v4 引擎 + C++17 游戏目标 `Spirebound`）
- `Classes/AppDelegate.*`：Cocos2d-x 应用生命周期与窗口初始化入口
- `Classes/battle/`：战斗引擎公共接口契约与核心实现（成员 A）
- `Classes/content/`：角色、卡牌、敌人、遗物与静态内容总表（成员 B）
- `Classes/adventure/`：单机冒险状态、第一章原创分支章节与进度持久化（成员 C）
- `Classes/ui/`：主菜单、角色选择、路线地图、共用战斗界面、战后选牌与胜负结算（成员 C）
- `proj.win32/`、`proj.linux/`：桌面平台启动入口
- `Resources/art/`：场景背景、角色/敌人立绘、遗物、卡框、卡牌插画与图标资源
- `Resources/fonts/`：跨平台开源中文字体及许可文件

## 本地构建（Windows + Visual Studio）

1. 将 **Cocos2d-x v4** SDK 放置到仓库根目录下的 `.cache/cocos2d-x-v4/`（或配置环境变量 `COCOS2DX_ROOT`，或在 CMake 时通过 `-DCOCOS2DX_ROOT_PATH=<路径>` 指定）。
2. 配置并编译（Windows 须使用 `Win32` 平台；若使用 CMake 4.x，须附带 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` 以兼容 Cocos2d-x v4 内部子脚本）：

```powershell
cmake -S . -B build/app -A Win32 "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"
cmake --build build/app --config Release --target Spirebound --parallel
```

3. 运行生成的可执行文件：

```powershell
.\build\app\bin\Spirebound\Release\Spirebound.exe
```

## 单机冒险操作说明

1. **主菜单**：点击「开始游戏（单机冒险）」进入角色选择；「双人联机」已通过 `ui::MultiplayerEntry` 预留接入点。
2. **角色选择**：点击底部角色头像切换查看角色血量、专属机制与初始遗物，点击「出发」进入第一章分支路线地图。
3. **分支路线地图**：点击脉动高亮的可达分支节点开战；点击右上角「牌组」可随时查看当前冒险牌组。
4. **战斗界面**：
   - 点击无需指定目标的卡牌（如防御、群体攻击）直接打出；点击单体攻击牌先选中，再点击目标敌人（或再次点击该牌攻击当前框选目标）打出。
   - 点击左下角「抽牌」或右下角「弃牌堆 / 消耗堆」可弹窗查看对应牌堆中的卡牌。
   - 右侧提供可折叠的有序战斗日志，界面中下方会给出非法操作（如能量不足、目标无效）的明确反馈。
   - 点击右下角「结束回合」进入敌方回合。
5. **战后选牌与结算**：普通战/精英战胜利后可 3 选 1 奖励牌加入牌组并带入后续战斗与首领战；击败首领或战败后进入结算界面，支持重新开始或返回主菜单。

## 第三方依赖与开源许可

- **Cocos2d-x v4**：游戏引擎框架（MIT License）。
- **WenQuanYi Micro Hei（文泉驿微米黑）**：位于 `Resources/fonts/wqy-microhei.ttc`，用于 Windows 与 Linux/WSL 一致的中文渲染，采用 **Apache License 2.0 / GPLv3** 双许可协议，完整版权与许可声明见 `Resources/fonts/LICENSE-wqy-microhei.txt`。
