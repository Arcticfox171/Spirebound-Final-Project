# Spirebound-Final-Project

程序设计范式期末小组项目 —— 基于 C++17 与 Cocos2d-x v4 的联机卡组构筑冒险游戏（参考《杀戮尖塔》）。

## 目录结构

- `CMakeLists.txt`：统一构建配置（Cocos2d-x v4 引擎 + C++17 游戏目标 `Spirebound`）
- `Classes/AppDelegate.*`：Cocos2d-x 应用生命周期与窗口初始化入口
- `Classes/battle/`：战斗引擎公共接口契约与核心实现（成员 A）
- `Classes/ui/`：主菜单、冒险流程与共用战斗界面（成员 C）
- `proj.win32/`、`proj.linux/`：桌面平台启动入口
- `Resources/`：游戏运行时资源目录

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
