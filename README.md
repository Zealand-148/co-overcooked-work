# 灶台小队 · 同济校园食堂

《程序设计范式》选题二，限时餐厅。游戏使用 **C++17 和 Cocos2d-x 4.0**。单人可完整游玩，也支持两台设备在同一局域网内协作。Windows 与 Android 共用场景、规则和 TCP 协议。

[面向对象答辩指南](docs/面向对象答辩指南.md) · [项目文档](docs/项目文档.md) · [代码规范与阅读示例](docs/代码规范.md) · [每日菜单与按需厨房](docs/每日菜单与按需厨房.md) · [美术与素材](docs/美术与素材.md) · [声音设计](docs/声音设计.md) · [音频素材来源](docs/音频素材来源.md) · [版本变化](docs/版本变化.md) · [AI 使用记录](ai-logs/README.md)

**[v1.3.1 最终版下载页](https://github.com/Zealand-148/co-overcooked-work/releases/tag/v1.3.1) · 中岛厨房与通用装盘** · [Windows 试玩包](https://github.com/Zealand-148/co-overcooked-work/releases/download/v1.3.1/StoveSquad-v1.3.1-Windows-x86.zip) · [Android 安装包](https://github.com/Zealand-148/co-overcooked-work/releases/download/v1.3.1/StoveSquad-v1.3.1-Android-arm64.apk) · [Android 安装说明](docs/Android安装说明.txt) · [一分钟入门](docs/Windows试玩指南.txt) · [中岛版选关画面](docs/screens/v1.3.0/menu.png)

完整解压 Windows 试玩包后运行 `Windows/StoveSquad.exe`。**先到左边排队顾客处，空手按 E 或空格接单**。顾客递票后才会显示倒计时。左侧下方窗口出餐收款。联机协议为 v7，两端都要完整更新，单换 EXE 会缺少新图集。

![四平路接单与校园任务](docs/screens/v1.3.0/orders.png)

[嘉定双岛实机画面](docs/screens/v1.3.0/fryer.png)

[嘉定封面](docs/screens/v1.3.0/autumn.png) · [食堂菜谱](docs/screens/v1.3.0/help.png) · [学苑食堂](docs/screens/v1.3.0/spring.png) · [秋谷苑](docs/screens/v1.3.0/island.png) · [通关结算](docs/screens/v1.3.0/result.png) · [场景实测日志](docs/screens/v1.3.0/scenes.txt) · [规则测试日志](docs/screens/v1.3.0/rules.txt)

本版沿用 v1.2.1 的两张中岛地图和操作方式，移植了小组成员的通用平台、叠盘外观的单盘实体、设备分配与寻路冲刺。见[执行日志](ai-logs/2026-12-27-islands.md)。

## 1. 试玩与操作

- **Windows**　使用 Release/交付包时，解压后打开 `Windows/StoveSquad.exe`；请保留程序旁的全部 DLL（包括 `glew32.dll`、`zlib1.dll`、`OpenAL32.dll` 等）和 `Resources` 文件夹。需要可用的 OpenGL 驱动和 Microsoft Visual C++ x86 运行库。存档目录 `Save` 需要可写。源码仓库请先按第 3 节构建。
- **Android**　提供 arm64-v8a 安装包 `StoveSquad-v1.3.1-Android-arm64.apk`，使用调试证书签名，建议使用 Android 7.0 及以上真机。横屏触控，联机使用同一局域网和 TCP 47077。v1.2.1 和环形厨房测试版均不能加入新版房间。
- **选关与今日菜单**　先点一张校区餐券；点“今日菜单 4/4：…”可从该校区菜单中自选 1–4 道（默认前 4 道，取消不改动）。确认后再选“单人开始”或“双人建房”。“加入房间”使用房主选定的地图和今日菜单。“玩法与菜谱”可查看十二款餐品的做法、校区和售价。

| 操作 | 触摸或鼠标 | 键盘 |
| --- | --- | --- |
| 移动 | 拖动左下摇杆，松手停止 | WASD 或方向键，松开保留朝向 |
| 冲刺 | — | 移动或点工位寻路时按住 Shift，体力耗尽后恢复至一半可再次冲刺 |
| 自动走近 | 点工位图标，跟随蓝色点线绕开障碍 | 按移动键可接管 |
| 接单、取放、加工、出餐 | 亮框后再点同一工位，或点右下按钮 | E 或空格 |
| 中途停止寻路 | 点“停止行走”或操作摇杆 | E、空格或移动键 |
| 暂停、继续 | 右上“暂停”，再点“继续营业” | P 或 Esc |
| 放大窗口 | 拖动窗口边缘，或点标题栏最大化按钮 | — |
| 全屏 / 还原 | — | F11 |
| 音乐开关 | 暂停面板或玩法页的“音乐：开/关” | M |
| 重开、返回 | 在暂停或结算界面选择 | 使用鼠标或触屏选择 |

窗口支持拖动放大和最大化，画面按 1280×720 设计坐标等比缩放并自动留边；F11 可在窗口与全屏之间切换。每个校区会保存历史最高营业额，结算时显示“最高营业额”或“新纪录”。

所有主要操作都有短音效：取放、切配、加热、烧焦、装盘、出餐、任务完成、订单超时、暂停/继续和按钮点击；切配与加热还有持续循环声。每个成功动作还会叠一声很短的奖励提示音。背景音乐使用 Zander Noriega 的《School of Quirks》（CC-BY 3.0，截取原曲 27 秒–1 分 52 秒，85 秒循环），默认开启，可在暂停面板或玩法页用“音乐：开/关”切换，也可按 M，选择会保存。音效设计与素材来源见 [声音设计](docs/声音设计.md) 和 [音频素材来源](docs/音频素材来源.md)。

**取放与交接**　木色备料台和绿色加号台都能暂存、交换和装盘。空手取回，手持空盘遇生料会交换，遇到合适的熟食会合盘。端盘可以直接从设备取成品。操作前看右下按钮。见[校友套餐装盘](docs/screens/v1.3.0/rice.png)。

一次只拿一件东西。**第一单建议做红烧大排**。取大排，到切配台放下，等 2.5 秒再取，去炉灶放下，等 4 秒取出。下锅累计满 8 秒会焦，焦菜取出后送回收桶。把熟大排放到装盘台，去餐盘架拿空盘，回同一张台合并，最后把红烧大排送到出餐口。也可以先把空盘放在装盘台。手上有东西时，先放在备料台才能接下一位的餐票。

| 菜品 | 校区 | 食材和工序 | 售价 | 接单时限 |
| --- | --- | --- | ---: | ---: |
| 红烧大排 | 四平路 | 大排拍松，炉灶煎 4 秒 | 12 元 | 55 秒 |
| 番茄炒蛋 | 四平路 | 番茄切块，调理台打蛋 1.5 秒，炒锅合炒 4.5 秒 | 9 元 | 75 秒 |
| 校友套餐 | 四平路 | 电饭煲蒸饭 8 秒，熟大排、烫青菜和一份米饭合盘 | 15 元 | 95 秒 |
| 油泼面 | 四平路 | 面坯切面，汤锅煮 6 秒，调味台泼油 2 秒 | 8 元 | 80 秒 |
| 海苔鸡翅 | 嘉定 | 鸡翅改刀，油炸 5 秒，调味台拌海苔 1.5 秒 | 13 元 | 85 秒 |
| 糖醋小排 | 嘉定 | 小排剁段，油炸 5 秒，糖醋锅裹汁 4 秒 | 14 元 | 90 秒 |
| 南昌炒面 | 嘉定 | 熟面和烫青菜一起进炒锅，合炒 5 秒 | 10 元 | 95 秒 |
| 肉饼蒸蛋 | 嘉定 | 调理台搅匀肉糜和鸡蛋 2 秒，蒸笼 8 秒，调味台淋酱油 1 秒 | 12 元 | 90 秒 |
| 奶茶 | 两校区 | 茶底放入饮料机，3 秒后取杯直送 | 6 元 | 55 秒 |
| 烤面包 | 两校区 | 整块面坯进烤箱，5 秒出炉 | 7 元 | 60 秒 |
| 午茶套餐 | 嘉定 | 烤面包与奶茶合盘 | 12 元 | 85 秒 |
| 大排面包 | 嘉定 | 烤面包与煎熟的大排合盘 | 16 元 | 90 秒 |

**今日菜单与按需厨房**　学苑食堂有 6 款候选菜，秋谷苑有 8 款。主菜单每个校区默认选中前 4 道，点今日菜单按钮可勾选 1–4 道并确认；请至少保留 1 道、最多 4 道。单人/房主的选择会随开局传入，厨房左上角的菜单栏会列出本局今日菜单及价格；伙伴在大厅与对局里看到房主发来的同一份菜单。顾客只循环点今日菜单里的菜；双人重开沿用当前菜单，返回主菜单后恢复默认选择。

**厨房和目标**　工位坐标沿用 v1.2.1。常用灶具自动增配到两台，需要切配时有三块砧板。选菜时可以预览目标，按菜单均价四舍五入到整元后乘 5，四平路最高 40 元，嘉定最高 55 元。默认两校区分别为 40 元和 55 元，单选奶茶为 30 元。详见[每日菜单与按需厨房](docs/每日菜单与按需厨房.md)。

切配台每次加工 2.5 秒。青菜先切后入汤锅烫 3 秒，熟面用切好的面条在汤锅煮 6 秒。炒锅等两样齐了才开火，放料顺序不限。电饭煲一次出三份，和蒸笼一样自动保温。炉灶、油炸锅、糖醋锅在做好后 4 秒烧焦，汤锅、烤箱为 5 秒，炒锅为 6 秒。按 P 暂停可随时查菜谱。

**合盘**　每次合并后，整盘会回到手里。把它放回任一平台再添下一份，或端盘直接从加工设备取成品。只可添加今日菜单中某份菜谱需要的食材，错误组合保留原物品。

| 校区 | 地图特色 | 时长 | 默认目标 | 并行订单 |
| --- | --- | --- | --- | --- |
| 四平路 · 学苑食堂 | 34 个工位、五格中岛、6 款餐品 | 180 秒 | 40 元 | 3 |
| 嘉定 · 秋谷苑 | 39 个工位、双岛、双烤箱、双饮料机、8 款餐品 | 210 秒 | 55 元 | 4 |

**校园任务**　学苑食堂的“校友返校”需要校友套餐，秋谷苑的“图书馆夜读”需要南昌炒面。每局首次交付仍有效的指定订单，全队额外获得 5 元营业补贴。任务菜不在今日菜单时任务卡不显示。例子见[校友返校实测](docs/screens/v1.3.0/mission.png)和[图书馆夜读实测](docs/screens/v1.3.0/night.png)。

交付正确只结算一单。同菜优先匹配实际剩余时间最短者，完全相同取编号最小者。错单保留餐品，烧焦与超时不收款。超时和出餐只释放名额，下一位顾客等待手动接单。达到目标后可继续营业，关卡倒计时归零才结算。暂停冻结关卡、订单和加工时间。

![双人联机实测，伙伴交付奶茶后营业额为 6 元](docs/screens/v1.3.0/guest.png)

## 2. 双人局域网

1. 两台设备使用同一版本，处于可互访的同一局域网。房主选关、确认今日菜单后点“双人建房”，大厅会显示自动挑选的本机 IPv4（优先有网关的 Wi-Fi/有线网卡，跳过 169.254 地址并降低虚拟网卡优先级）。房间使用 TCP 47077，同一台电脑只能同时开一个房间。
2. 伙伴点“加入房间”，点击[地址框](docs/screens/v1.1.0/join.png)，输入房主 IPv4，不含端口。Windows 支持 F11 全屏输入、Ctrl+A 全选和 Ctrl+V 粘贴完整地址。点“作为新伙伴加入”。双方准备后由房主开始。房主执行规则、生成快照，两端都能暂停，重开由房主操作。
3. 若 Windows 防火墙拦截连接，房主可在可信网络中点“放行防火墙”并同意系统授权，或以管理员身份运行包内的 `Windows/允许局域网联机.bat`。新增规则仅允许本地子网访问当前游戏程序的入站 TCP 47077。伙伴无需改设置。仍连不上时请核对 IP、版本及路由器的访客网络或 AP 隔离设置。
4. 伙伴掉线后双方都能看到状态。营业或暂停期间，房主检测到掉线后保留席位 60 秒。点击“重连”，或回菜单选择“加入房间 / 重连”里的“恢复上次席位”。原令牌和地址只在成功入房后更新。超时后由房主重开，伙伴再作为新人加入。
5. 房主退出即结束房间。目前没有公网中继、自动发现或房主迁移功能。仅在可信局域网使用。

## 3. 源码结构与环境

| 目录 | 职责 |
| --- | --- |
| `Classes/core` | 会话状态机、地图、碰撞与寻路、物品、菜谱 |
| `Classes/net` | 房间控制器、协议、网络线程 |
| `Classes/ui` | 菜单、对局、棋盘视图、控件与图集 |
| `Classes/AppDelegate.*` | 平台生命周期与 1280×720 等比留边显示 |
| `proj.android`、`proj.win32` | 启动、资源加载和平台桥接 |
| `Resources` | 两张建筑版画、像素厨房、设备与菜品图集、四向厨师和 `audio/` 短音效 |
| `tests`、`vs` | 独立规则测试、Cocos 场景测试、VS 阅读与调试工程 |
| `third_party`、`tools` | nlohmann/json、引擎安装、模型渲染、打包和音效工具 |

两端均需 Cocos2d-x 4.0、预编译库 metal-support-22、nlohmann/json 3.11.3。Windows 游戏使用 x86 MSVC，实测为 Visual Studio 18 / MSVC 19.52、CMake 4.3.1、Ninja。规则测试可单独用 x64。Android 使用 JDK 17、Gradle 7.5.1、AGP 7.4.2、SDK 33、build-tools 30.0.3 和 33.0.2、NDK 23.1.7779620、CMake 3.22.1。建议把源码解压到短英文路径。

### 准备引擎

已安装 `third_party/cocos2d-x` 时跳过。课程交付包在 `Source` 旁提供 `offline` 目录，可使用 Python 3.9 以上版本在项目根目录执行以下命令。脚本会替换原有引擎目录，请先保留其中的自定义改动。

```powershell
python tools/setup_deps.py --engine-zip ../offline/cocos2d-x-4.0-core.zip --deps-zip ../offline/metal-support-22-arm64-win32-release.zip
```

GitHub 源码仓库不包含 `offline/` 压缩包；如没有离线包，直接运行 `python tools/setup_deps.py` 下载官方版本。离线包只涵盖游戏使用的引擎代码和目标平台库，仍需要本机编译工具及 Gradle 插件。json.hpp 已随源码提供。

### Windows 可执行程序

在 **x86 Native Tools Command Prompt for VS** 打开项目根目录。官方桌面预编译库是 32 位，不能用 x64 工具链构建游戏。

```bat
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_EDITOR_COCOSTUDIO=OFF -DBUILD_EXTENSIONS=OFF
cmake --build build-win --target StoveSquad --parallel 8
build-win\bin\StoveSquad\StoveSquad.exe
```

### Android 安装包

需要 JDK 17、Android SDK（platform 33、build-tools 30.0.3 与 33.0.2、platform-tools）、NDK 23.1.7779620、CMake 3.22.1，以及 Cocos2d-x 4.0 的 Android 预编译库。配置 `ANDROID_HOME` 或在 `proj.android/local.properties` 填写 `sdk.dir`。以下命令从项目根目录执行，使用项目内的引擎。

```bat
cd proj.android
set "COCOS2DX_ROOT=%CD%\..\third_party\cocos2d-x"
gradlew.bat :app:assembleRelease
```

输出在 `proj.android/app/build/outputs/apk/release/app-release.apk`，只包含 `arm64-v8a`，使用本机 debug 签名，用于课程演示，建议使用 Android 7.0 及以上真机。引擎静态库 `cpp_android_spec` 需要根 CMake 文件显式设置的 ANDROID 与 USE_FILE32API 宏。Gradle 自动把 `Resources` 复制到 assets；换图后需重新打包 APK。

## 4. 测试与复现

**规则与联机**　无需 Cocos，在 x64 Native Tools Command Prompt 中运行。也可用 VS 2022 的 `vs/StoveSquad.sln` 以 Debug x64 调试规则测试。这个解决方案将 Cocos 场景文件列为浏览项。

```bat
if not exist build mkdir build
cl /nologo /std:c++17 /utf-8 /EHsc /W4 /O2 /IClasses /Ithird_party Classes\core\*.cpp Classes\net\*.cpp tests\GameTests.cpp /Fo:build\ /Fe:build\game-tests.exe ws2_32.lib
build\game-tests.exe
```

本轮实测 17 组 **1200 项断言**通过，覆盖四向转身、冲刺体力、双人交接、端盘接菜、两关可达性、交付、碰撞、暂停、烧焦、超时、顾客交单、调饮与烘烤、双料合炒、三份米饭、订单时限、任务奖励、畸形协议消息、并发、房主端口冲突、本机 TCP 重连，以及今日菜单校验、按需厨房工位映射、重开与重连沿用菜单。

**场景集成**　用 x86 环境单独构建到 `build-ui`。这个测试程序在隐藏的 OpenGL 窗口内向 Cocos 派发按键和触摸事件，完成操作后自行退出。请勿把它当作玩家版本分发。

```bat
cmake -S . -B build-ui -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_EDITOR_COCOSTUDIO=OFF -DBUILD_EXTENSIONS=OFF -DSTOVE_SCENE_TESTS=ON
cmake --build build-ui --target StoveSquad --parallel 8
rem 可选的 F11 实测会切换显示模式并短暂使用 TCP 47077，请先关闭已有房主。
set STOVE_TEST_FULLSCREEN=1
start /wait "" build-ui\bin\StoveSquad\StoveSquad.exe
set STOVE_TEST_FULLSCREEN=
type build-ui\bin\StoveSquad\Save\scenes.log
```

18 项场景检查通过，覆盖菜单、按需厨房、加工与交付、暂停重开、F11 全屏地址输入和回环 TCP 联机。另用以下命令启动两个独立的 Windows 游戏进程。测试需要已连接的局域网网卡和空闲的 TCP 47077，两个临时目录分别保存房主和伙伴的进度。

```bat
python tools/test_lan_pair.py build-ui
```

双进程实测通过。房主只选奶茶并接单，伙伴制茶、暂停、离开并恢复席位。交付后两边都显示 6 元，订单清空。重开时菜单保留、营业额归零。详见[房主日志](docs/screens/v1.3.0/host.txt)、[伙伴日志](docs/screens/v1.3.0/guest.txt)和[房主画面](docs/screens/v1.3.0/host.png)。测试经同一台 Windows 电脑的 Wi-Fi IPv4 完成。Android 包已校验签名和资源，尚未在两台实体设备之间或 Android 真机上验证。

## 5. 来源与提交说明

- [Cocos2d-x 4.0](https://github.com/cocos2d/cocos2d-x/tree/cocos2d-x-4.0) 和 [nlohmann/json 3.11.3](https://github.com/nlohmann/json/tree/v3.11.3) 使用 MIT 许可。预编译库来自 [metal-support-22](https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/tree/metal-support-22)，组件许可已整理到本仓库 `licenses/` 目录，离线引擎包内也保留原始许可。
- 建筑版画和食堂图标使用 AI 辅助编写的 SVG 矢量路径，本版双校区背景、菜品、设备与厨师图集由内置图像生成工具辅助绘制，运行时由 Cocos 组合。红烧大排、油泼面、南昌炒面取材于学校介绍，校友套餐由校友回忆改编。详见[美术与素材](docs/美术与素材.md)。
- 沿用的代码和本轮修改均使用了 AI 辅助。对应文件见[项目文档](docs/项目文档.md)第 9 节及 [AI 记录](ai-logs/README.md)。提交时应保留团队原仓库的真实 Git 历史，附上相关完整对话记录。
