# 灶台小队 StoveSquad（选题二：限时餐厅）

基于 **Cocos2d-x 4.0 + C++17** 的 Windows / Android 游戏，实现《2026 年程序设计范式期末项目说明》PDF 中
「选题二　限时餐厅（参考《胡闹厨房》）」的全部基础功能，并额外实现局域网双设备合作与断线重连。
PDF 原文副本位于仓库根目录 `2026年程序设计范式期末项目说明.pdf`（提交时请随项目一并保留）。

- 目标平台：Windows Win32 桌面端、Android 5.0（API 21）及以上，**arm64-v8a**，横屏
- 设计分辨率：1280×720，`SHOW_ALL` 等比缩放，不同屏幕比例留边而不裁切
- 图形：`DrawNode / LayerColor / Label` 绘制 2D 厨房，`Sprite3D / Mesh` 生成原创小熊猫厨师。使用系统字体
- 联机：同一局域网内两台设备，一台建房（权威服务端），另一台输入房主 IPv4 加入，TCP 端口 **47077**

---

## Windows 快速开始

解压整个运行包，保留同目录 DLL，双击 **StoveSquad.exe**。鼠标选厨房和模式，WASD 或方向键移动，E 或空格交互，Esc 暂停或继续。单人或房主可在暂停、结算时按 R 重开。拖动窗口边框可缩放。Windows 失焦时单人和房主自动暂停，伙伴停止移动。

第一次玩可先在阳光小厨拿空餐盘，放在下方装盘台。再取番茄，切好后加热，出现红色「快取」时拿走。回到装盘台合并，带到出餐口交单。靠近工位会出现橙框和底部文字提示。完整配方见「营业指南」。

![主菜单](docs/screens/menu.png)
![阳光小厨出餐](docs/screens/served.png)

### 从源码生成 Windows 版本

安装 Visual Studio 的「使用 C++ 的桌面开发」、Windows SDK、CMake 与 Python 3.10+。本次验证使用 Windows 11、VS 2026 Community、MSVC 14.52、CMake 4.3、Python 3.14。在 VS Developer PowerShell 中从仓库根目录执行下列命令。Windows 官方预编译库为 x86，必须选择 Win32。

```powershell
# 首次构建准备引擎。已有完整引擎时跳过，此脚本会重建 third_party/cocos2d-x
python tools/setup_deps.py
cmake -S . -B build/win32 -G "Visual Studio 18 2026" -A Win32 "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" -DSTOVE_DESKTOP_SMOKE=ON
cmake --build build/win32 --config Release --target StoveSquad --parallel 5
& ./build/win32/bin/StoveSquad/Release/StoveSquad.exe
```

VS 2022 可将生成器改为 `Visual Studio 17 2022`，该组合尚未实测。引擎在别处时，配置命令可增加 `"-DKITCHEN_COCOS_ROOT=D:/path/to/cocos2d-x"`。发布时复制整个 Release 目录并附许可文件，目标机需有 Visual C++ x86 运行时及支持 OpenGL 的驱动。仓库已有 `vs/StoveSquad.sln` 仍只编译原生测试。

### 可选桌面验收

上面启用了 `STOVE_DESKTOP_SMOKE`，默认关闭。运行以下命令会自动打开游戏并退出，在指定目录写入 13 张截图和 smoke.log。运行中请勿切换窗口。测试会短暂创建局域网房间，截图 lobby.png 含本机地址，分享前请检查。

```powershell
$exe = (Resolve-Path ./build/win32/bin/StoveSquad/Release/StoveSquad.exe).Path
New-Item -ItemType Directory -Force build/screens | Out-Null
Push-Location build/screens
try {
    & $exe --smoke-test | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "检查 smoke.log 中的 missing 或 failed" }
} finally { Pop-Location }
```

[Windows 升级执行日志和后续方向](docs/Windows升级执行日志.md)

## 1. 开发环境与依赖版本

| 项目 | 版本 |
| --- | --- |
| Cocos2d-x | 4.0（官方 tag `cocos2d-x-4.0`） |
| Cocos 预编译第三方库 | `metal-support-22`（`external/config.json` 指定） |
| nlohmann/json | 3.11.3，单头文件，已随项目放在 `third_party/json.hpp` |
| Android Gradle Plugin | 7.4.2 |
| Gradle | 7.5.1（仓库已带 wrapper） |
| compileSdk / targetSdk | 33 |
| minSdk | 21 |
| NDK | 23.1.7779620（r23b） |
| CMake | 3.22.1 |
| JDK | 17 |
| C++ 标准 | C++17（`-frtti -fexceptions -fsigned-char`） |

本机验证环境：Windows 11 + JDK 17.0.20.1 + MinGW-w64 G++（仅用于运行原生测试）。

## 2. 目录结构

```
Classes/core/    纯 C++ 规则层：地图、菜谱、会话状态机、数据结构（不依赖 Cocos）
Classes/net/     协议编解码、房间权威控制器、TCP 局域网传输（不依赖 Cocos）
Classes/ui/      Cocos 场景、控件、菜单与对局界面
Classes/AppDelegate.*  应用生命周期与分辨率适配
proj.win32/      Windows 应用入口（通过根目录 CMake 工程构建）
proj.android/    Android Studio / Gradle 工程（Activity、Manifest、CMake 入口）
third_party/     第三方源码（json.hpp）与未提交的 Cocos 引擎目录
tests/           92 项独立断言，以及可选 Cocos 桌面界面回归测试
vs/              Visual Studio 2022 解决方案（浏览全部源码 + 调试测试）
tools/setup_deps.py   一键准备 Cocos 引擎与预编译依赖
docs/项目文档.md       设计说明、文档依据对照、假设与边界情况
docs/优化说明.md       本轮审查发现的缺陷、已做优化与后续方向
团队分工/              三人任务拆分、文件所有权与验收标准
ai-logs/               AI 对话记录（按 S1 / S2 / S3 归档）
Resources/       运行时资源目录（本游戏无二进制素材，保留占位说明）
```

## 3. 构建步骤（生成可安装 APK）

```bash
# (1) 准备引擎：下载 cocos2d-x 4.0 及官方预编译库到 third_party/cocos2d-x
python tools/setup_deps.py
# 离线时：python tools/setup_deps.py --engine-zip X.zip --deps-zip Y.zip

# (2) 安装 Android SDK；需包含 platforms;android-33、build-tools;33.0.2、
#     ndk;23.1.7779620、cmake;3.22.1、platform-tools
#     设置环境变量 ANDROID_HOME / ANDROID_SDK_ROOT，
#     或在 proj.android/local.properties 写入 sdk.dir=<SDK 绝对路径>

# (3) 构建 debug APK（已用 debug 签名，可直接安装）
cd proj.android
./gradlew assembleDebug          # Windows 使用 gradlew.bat assembleDebug

# (4) 产物
#     proj.android/app/build/outputs/apk/debug/app-debug.apk
```

也可用 `./gradlew assembleRelease`（当前 release 复用 debug 签名，便于课程演示；
正式发布请换成自己的 keystore）。

> 构建路径请尽量使用纯英文目录。Windows 上 NDK/CMake 对含中文的路径兼容性较差。

> **引擎兼容性**：Cocos2d-x 4.0 的 `cpp_android_spec` 静态库不链接 `cocos2d`，
> 因此不会继承引擎的 `ANDROID / USE_FILE32API` 编译宏。本项目 `CMakeLists.txt`
> 已显式为该目标补上这两个宏，以适配 AGP 7.4.2 + NDK 23.1 的构建；请勿删除该行。

### 在 Visual Studio 2022 中打开（阅读 / 调试 / 跑测试）

仓库已附带 `vs/StoveSquad.sln`（VS 2022 Community、平台工具集 v143、平台 x64）：

1. 双击 `vs/StoveSquad.sln`，或在 VS 起始窗口选「打开项目或解决方案」。
2. 解决方案资源管理器按「核心规则 / 联机与协议 / 界面层（需 Cocos）/ 测试 / 应用入口 / 第三方 / 文档与构建」分类列出**全部源码**，可直接阅读、搜索、加断点。
3. 工具栏选 `Debug | x64`，按 **F5** 编译运行 `tests/GameTests.cpp`，控制台应输出 `92 assertions passed`；推荐在 `GameSession::Interact`、`RecipeBook::Matches`、`RoomController::Apply` 下单步调试。
4. 工程已配置 `/utf-8`（源码为 UTF-8 无 BOM，否则中文字符串触发 C4819）、C++17、包含目录 `Classes` 与 `third_party`、链接 `ws2_32.lib`。若报工具集或 SDK 错误，用 Visual Studio Installer 勾选「使用 C++ 的桌面开发」。
5. `Classes/ui/`、`AppDelegate.cpp`、`proj.android/app/jni/main.cpp` 仅作为浏览项加入，已标记「从生成中排除」——它们依赖 Cocos2d-x 头文件和 Android NDK，桌面 MSVC 不能直接编译。

> **VS 不负责生成 APK**：安卓包仍按第 3 节用 Gradle 构建。在 VS 里改完源码后，执行 `./gradlew assembleDebug` 重新打包即可；若使用纯英文构建目录，记得同步改动。

---

## 4. 运行与操作

1. 安装 APK 后打开应用，进入主菜单，可查看「营业指南」。
2. 选择 **阳光小厨** 或 **环岛餐厅**，点「单人开始」即可完整游玩一局。
3. 对局中：左下虚拟摇杆移动；靠近工位后点右下「交互」拾取 / 放置 / 加工 / 装盘 / 出餐 / 丢弃。
4. 右上「暂停」进入暂停界面，可继续、重新开始或返回菜单；关卡计时结束显示得分与达标结果。

### 局域网联机准备步骤

1. 两台设备连接**同一局域网**，关闭移动数据下的 AP 隔离 / 访客网络。
2. 房主：主菜单选择地图 →「创建双人房间」，界面显示本机 IPv4 与端口 `47077`。
3. 伙伴：主菜单 →「加入或恢复房间」，输入房主 IPv4（仅四段 0–255，不要带端口或域名）→「作为新伙伴加入」。
4. 双方在大厅点「准备 / 取消准备」；两名玩家均在线且已准备后，房主点「开始营业」。
5. 房主设备是**权威服务端**：移动、碰撞、加工计时、订单与计分都由房主判定，伙伴端只发操作、收快照。
6. 伙伴断线后角色立即停止移动，席位保留 60 秒；断线后界面右下角立即出现「重连」按钮（暂停或结算面板打开时也可直接点），点击即用保存的令牌恢复当前关卡；也可返回主菜单「加入或恢复房间」→「使用保存的令牌恢复」。过期或房主重开局后需重新加入。
7. 首次运行会申请网络权限（安装时授予）；若连接失败，请检查 IP、防火墙、路由器隔离与端口占用。

## 5. 游戏规则摘要

| 菜品 | 组成 | 分值 |
| --- | --- | --- |
| 暖心番茄汤 | 番茄 → 切配 → 加热 → 装盘 | 100 |
| 香煎鸡排 | 鸡肉 → 切配 → 加热 → 装盘 | 140 |
| 田园双蔬 | 番茄 + 洋葱，分别切配、加热，合并到同一餐盘 | 200 |

- 3 种食材（番茄、洋葱、鸡肉）；工位：3 个取料台、餐盘架、切配台、炉灶、装盘台、出餐口、回收桶。
- 切配 2.5 s，加热 4 s；食材下锅后累计 8 s 仍未取出会烧焦，焦菜只能丢弃。
- 一局可同时存在多张订单（阳光小厨 3 张、环岛餐厅 4 张），各自独立倒计时；同菜多单按**剩余时间最少者优先、订单号小者优先**匹配。
- 错单、焦菜、超时订单均不得分并显示原因；正确交付只结算对应的一张订单。
- 两张原创地图在工位布局与订单组合上不同；关卡分别 180 s / 210 s，目标 400 / 500 分。
- 暂停时关卡、订单与加工计时一并冻结；重开恢复关卡初始状态。

## 6. 运行测试（无需安卓设备）

规则层与网络层不依赖 Cocos，可在桌面直接用 C++17 编译运行：

```bash
# Windows (MSVC x64，在「x64 Native Tools Command Prompt for VS」中执行)
cl /nologo /std:c++17 /utf-8 /EHsc /O2 /IClasses /Ithird_party ^
  Classes\core\*.cpp Classes\net\*.cpp tests\GameTests.cpp /Fe:build\game-tests.exe ws2_32.lib
build\game-tests.exe

# 或者 Windows (MinGW-w64)，需安装 g++
g++ -std=c++17 -Wall -Wextra -Wpedantic -pthread -IClasses -Ithird_party \
  Classes/core/*.cpp Classes/net/*.cpp tests/GameTests.cpp -o build/game-tests.exe -lws2_32
./build/game-tests.exe
```

测试覆盖：完整出餐链路、双手/工位约束、碰撞与非法输入、暂停、烧焦、重开、
两张地图、订单序列循环补充、协议坏数据、并发访问、本机 TCP 加入 / 断线 / 令牌重连 /
会话过期 / 重复令牌 / 重连续号 / 坏快照。

## 7. 第三方来源与 AI 生成代码声明

- **Cocos2d-x 4.0**：MIT License，官方仓库 `https://github.com/cocos2d/cocos2d-x`；
  仅作为引擎依赖，源码与预编译库统一放在 `third_party/cocos2d-x/`，与团队代码分目录存放。
- **nlohmann/json 3.11.3**：MIT License，`https://github.com/nlohmann/json`；用途：网络消息与快照序列化；
  单头文件位于 `third_party/json.hpp`。
- 桌面 UI 布局参考 [Refactoring UI Skill](https://github.com/edisonmbli/refactoring-ui-skill) 的视觉层级、对比和主次操作原则。未引入该项目代码或运行依赖。
- 未使用任何第三方美术、字体或音频素材；界面图形为本项目原创程序化绘制。
- 本项目代码由 AI 辅助生成（含 `Classes/`、`tests/`、`proj.android/` 中的实现）。
  按 PDF 第 2 节第 4 条要求，提交时须一并附上与 AI 的完整对话记录，并在 `docs/项目文档.md`
  中列出对应模块；各成员负责的模块与 AI 记录归档位置见 `团队分工/三人任务拆分.md` 与 `ai-logs/`。
  答辩负责成员应能解释规则层、协议层与界面层的执行逻辑和边界处理。

## 8. 已知限制

- 联机限定局域网 TCP，不提供互联网中继或房间自动发现（文档未要求，且需服务端）。
- 房主退出即结束该房间；伙伴不能单方面接管权威状态，避免双端判定分叉。
- 每个房间仅两个席位；同一令牌不允许同时存在两个在线连接。
- 评分/难度参数（时长、目标分、订单间隔）为按文档自行设计的合理数值，见 `docs/项目文档.md`。
