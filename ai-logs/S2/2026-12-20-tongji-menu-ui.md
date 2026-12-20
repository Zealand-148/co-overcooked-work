# 2026-12-20 同济菜单三代并排 UI 与五关规则重做

本条为 AI 辅助开发摘要，不代替完整对话原件。按仓库职责归入 S2，未认定具体成员或虚构人工修改。

## 对应代码

- `Classes/core/GameTypes.h`、`Recipe.*`、`KitchenMap.*`、`GameSession.*`
- `Classes/net/Protocol.*`、`RoomController.*`
- `Classes/ui/TongjiTheme.h`、`Widgets.*`、`MainScene.*`、`KitchenScene.*`、`KitchenArt.cpp`、`Chef3D.cpp`
- `tests/GameTests.cpp`、`tests/DesktopSmoke.cpp`
- `docs/同济主题菜谱方案.md`、`docs/项目文档.md`、`docs/Windows升级执行日志.md`、`docs/screens/`

## 我提的问题

> https://github.com/Zealand-148/co-overcooked-work/pull/1 这是我的团队最新的版本，你在这个版本的ui上重新开始跑一版，实现我说的同济菜单的创意。

「同济菜单的创意」来自 `docs/同济主题菜谱方案.md`：同济蓝 / 樱花粉主题、学苑 / 西苑 / 夜宵档 / 嘉定 / 樱花五个窗口、14 道菜按 v1 / v2 / v3 三代递增、同舟共济 +20%、校庆日 1907、樱花季。

## AI 给了什么

- 在 PR #1 分支（`feat/s2-windows-kitchen`，`4269a9c`）上重写规则层：5 个关卡、15 种食材、26 种工位、14 道菜，`Order` / `Item` 带 `contributors[2]`，`GameSession(LevelId, player_count, anniversary)`，协议版本升到 2。
- 新增 `TongjiTheme.h` 统一色板；`MainScene` 重排为主菜单（五张食堂卡 + v1/v2/v3 页签 + 三代并排对比弹窗 + 校庆日开关 + 14 道菜营业指南），`KitchenScene` 重做 HUD、事件栏和暂停 / 结算弹窗。
- `tests/GameTests.cpp` 按新规则重写到 13 组 866 项断言；`tests/DesktopSmoke.cpp` 重写为 17 个截图点。
- 实机截图后用 OCR 做了一轮真实截图评审，修掉 3 类文字折行问题（见下）。

## 我改了什么 / 为什么不直接用

1. **规则层事件文案改成按语义断行**。界面右侧事件栏只有 210 px 宽、19 px 字号，自动换行会把「营业」「时间」拆到两行。改在 `GameSession` 的事件文案里写 `\n`（如「校庆日 1907 特别营业\n订单更快 · 目标更高」「正确交付订单 #3\n+180 分\n同舟共济 +20%」），界面层不再猜断点；测试仍按子串断言（`同舟共济 +20%`、`校庆日`、`樱花季`）。
2. **三代对比与营业指南手工断行**。300 px 列宽下「糯米粉」被折成「糯米 / 米粉」、右栏把「在线」「令牌」「磨浆 3s」拆开；改为在菜名、食材、价格之间手工换行，并在 `ShowVersionDialog` / `ShowHelp` 里注释说明断行规则。
3. **按钮字号下限**。`Widgets.cpp` 原公式 `min(26, 高 × 0.40)` 让 30 px 高的卡片按钮只有 12 px 字；改为 `clamp(高 × 0.44, 13, 26)`，最小按钮 13 px，其余按钮同比放大，检查过最长的「准备 / 取消准备」「使用保存的令牌恢复」不会溢出。
4. **原生测试与实现对齐**。测试里手写的可达判定与游戏不一致：交互余量 40 px 贴着游戏的 42 px 导致路径点取整后掉出范围；最近工位平局规则用 `<` 而游戏用 `<=`；碰撞断言硬编码坐标与墙的实际几何不符；合并餐盘后餐盘回到手上、测试却直接取下一食材。分别改为 36 px 余量、`<=`、按 `session.stations()` / `level().walls` 几何推导边界、合并后补一次放回装盘台。
5. **截图验证方式**。本机 `--smoke-test` 的 17 个截图点全部走到且文字断言全过，但引擎内置 `captureScreen` 回调全部 `failed`（`ProgramGL::compileProgram: failed to link program`）。改用外部 Win32 `PrintWindow` 驱动点击和按键，实机跑完整流程截 15 张图并逐张 OCR 核对；该限制已写进 README 与执行日志。

## 最终落地的设计

规则层只认 `LevelId / RecipeId / Ingredient / StationType` 数据表，界面层只渲染快照；同济菜单的「三代」在数据上是 5 个关卡 + 14 道菜，在表现上是同一套 `MainScene` 卡片按 `LevelVersion()` 着色、筛选与并排对比，因此新增一代只需要加关卡和菜谱数据，不改界面结构。
