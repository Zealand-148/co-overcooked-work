# 2026-12-18 断线倒计时与订单 ID 校验

## 对应代码
- `Classes/core/GameTypes.h`（新增 `kReconnectRetentionSeconds = 60.0F`）
- `Classes/net/RoomController.cpp`（保留期改用共享常量）
- `Classes/net/Protocol.cpp`（快照分数、订单 id 校验）
- `Classes/ui/KitchenScene.h`、`Classes/ui/KitchenScene.cpp`（伙伴端断线倒计时）
- `tests/GameTests.cpp`（新增 4 条断言）

## 我提的问题
继续做一轮审查：伙伴断线后界面还能不能正确提示？快照解析还有没有能实际触发的缺口？

## AI 给了什么
1. 伙伴端倒计时只读房主快照里的 `reconnect_seconds`，断线后收不到快照，数字冻结在 60 s；应在本地按帧递减，到 0 后明确提示席位已过期。
2. `SnapshotFromJson` 未拒绝负分、订单 `id == 0` 或重复订单 id；重复 id 会让两张订单卡片互相覆盖。
3. 60 s 的保留时长在 `RoomController` 写死，建议提成 `GameTypes.h` 的常量，界面与房间共用。

## 我改了什么 / 为什么不直接用
- 只在 Playing/Paused 阶段由在线变离线时启动倒计时，避免大厅/结算阶段的正常断线也显示「席位保留」；重新 `join_ok` 清零 `reconnect_seconds_` 与 `reconnect_expired_`。
- 显示用 `std::ceil` 向上取整，避免 59.2 s 被截断成 59 s 让玩家以为更早过期。
- 订单 id 用 `std::set<uint64_t>` 判重，`id == 0` 直接拒绝；分数两个字段都校验非负。
- 新增断言后总数为 87，同步更新了 README、项目文档、优化说明与分工文档中的数字。

## 最终落地的设计
伙伴端断线后本地显示 60 s 倒计时，到点提示返回菜单；快照协议拒绝负分、零订单 id 与重复订单 id；保留时长由 `kReconnectRetentionSeconds` 统一。
