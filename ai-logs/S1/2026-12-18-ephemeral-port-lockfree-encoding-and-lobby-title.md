# 2026-12-18 动态端口、锁外编码与大厅标题修正

## 对应代码
- `Classes/net/LanTransport.h`、`Classes/net/LanTransport.cpp`（`BoundPort()`、`AppendPayload()`、`BroadcastSnapshots()`）
- `Classes/ui/KitchenScene.cpp`（`RefreshPhaseOverlay()` 大厅标题改读快照）
- `tests/GameTests.cpp`（`TestLanTransport` 改用临时端口）

## 我提的问题
继续做一轮代码审查与优化：处理上一轮遗留的 P1 项，并检查是否还有能实际触发的界面/联机缺陷。

## AI 给了什么
1. 指出加入房间入口固定以 `SunnyKitchen` 创建场景，伙伴端大厅标题用 `requested_level_` 判断会显示错误地图；应读房主发来的权威快照。
2. 指出 `BroadcastSnapshots()` 在持 `command_mutex` 时做 JSON 编码，会与网络线程的发送缓冲操作争锁；建议锁外编码一次再分发。
3. 指出 `TestLanTransport` 固定端口在 CI 上可能冲突；建议 `StartHost(0, ...)` 动态分配并用 `getsockname` 读回实际端口。

## 我改了什么 / 为什么不直接用
- 复核 `RefreshPhaseOverlay` 在大厅分支每次都会重建节点（只有非大厅分支才走增量更新），直接改用 `snapshot_->level_id`，无需额外状态。
- 把 `AppendFrame` 的帧封装拆成 `AppendPayload(payload, output)`，`AppendFrame` 复用，避免重复代码；编码仍在锁外。
- `StartHost` 绑定成功后用 `getsockname` 取端口，失败则关闭 socket 返回 false；`Stop()` 清零。测试断言改为「成功且端口非 0」。
- 断言总数仍为 83，README/项目文档中的数字不变。

## 最终落地的设计
测试向系统申请临时端口并通过 `LanTransport::BoundPort()` 连接；快照广播锁外编码一次、锁内分发；大厅标题以权威快照的关卡为准。
