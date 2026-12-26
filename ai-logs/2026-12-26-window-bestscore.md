# 2026-12-26 窗口适配与最佳成绩迭代记录

## 用户需求

> 再次基础上能不能再迭代一版本，另外，我在测试exe的时候发现不能将它放大来玩，这个问题你能不能解决一下

## 本轮改动

| 范围 | 改动 |
|---|---|
| 窗口 | `AppDelegate` 创建桌面窗口时把 `resizable` 设为 `true`，允许拖动边缘和最大化；设计分辨率继续使用 `1280×720 + SHOW_ALL`。 |
| 全屏 | `AppDelegate` 注册全局 `EventListenerKeyboard`，F11 调用 `GLViewImpl::setFullscreen()` / `setWindowed(1280, 720)`；不依赖当前场景。 |
| 最佳成绩 | `KitchenScene` 在结算时按 `snapshot.level_id` 读写 `UserDefault` 的 `best_score_<level>`；更高分显示“新纪录”，否则显示“最佳成绩”。 |
| 帮助与文档 | 主菜单帮助页加入 F11 提示；README、项目文档、答辩指南、版本变化同步更新。 |
| 构建 | 重新构建 Windows x86 版本；`GameTests`、`SceneTests` 复跑。 |

## 为什么这样分层

- 窗口缩放和全屏是平台/表现层行为，放在 `AppDelegate`，不修改 `GameSession` 或 `RoomController`。
- 最佳成绩是本地展示数据，放在 `KitchenScene` + `UserDefault`，不进入 `GameSnapshot`，不参与联机判定。
- F11 使用全局键盘监听，避免每个场景重复注册；`KitchenScene` 自己的按键监听继续负责移动、暂停和交互。

## 验证

- `GameTests`：10 组、178 项断言通过。
- `SceneTests`：7 项场景测试通过（菜单、弹窗、键盘、摇杆、寻路、加工、出餐、暂停、重开、结算）。
- 窗口样式：`ThickFrame=True`、`MaximizeBox=True`。
- F11：真实键盘注入后，窗口从 868×517 切换到 1707×1067 全屏（DPI 虚拟化坐标）。
- Windows x86 构建成功；Android APK 未重建（本机缺少 Android SDK/NDK）。

## 备注

- 新 Windows 包必须带上构建目录中的全部 DLL；旧包只带 `glew32.dll`、`zlib1.dll` 已不够。
- Android 源码已同步最佳成绩逻辑；协议仍为 v2，没有新增网络字段。
