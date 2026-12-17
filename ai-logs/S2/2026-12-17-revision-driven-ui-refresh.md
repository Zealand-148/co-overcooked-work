# 2026-12-17 按 revision 增量刷新 UI 与网络状态拆分

## 对应代码
- `Classes/ui/KitchenScene.h`（`RefreshNetworkStatus()`、`last_rendered_revision_`）
- `Classes/ui/KitchenScene.cpp`（`RefreshView()`、`update()`、`StartRuntime()`、`Send()`、`join_ok` 分支）

## 我提的问题
审查 `kitchen-lan` 并优化性能与可维护性。

## AI 给了什么
指出 `KitchenScene::update` 每 75 ms 无条件调用 `RefreshView()`，而 `RefreshView` 会 `removeAllChildren()` 重建全部订单卡和动态地图节点；建议记录 `last_rendered_revision_`，只在 `snapshot_->revision` 变化时重建，并把网络状态标签刷新拆成独立的 `RefreshNetworkStatus()` 每帧照常调用。

## 我改了什么 / 为什么不直接用
- 没有直接照搬「只在 revision 变化时什么都不做」：网络延迟与倒计时标签需要定期刷新，所以拆出了 `RefreshNetworkStatus()`，`update()` 里每 0.075 s 仍然调用它。
- 检查了所有直接给 `snapshot_` 赋值的路径（`Send()`、`StartRuntime()`、`join_ok`、`update`），分别同步 `last_rendered_revision_`，避免出现「状态变了但不再刷新」。
- 说明：`Classes/ui/` 依赖 Cocos 头文件，本机没有引擎源码与 Android SDK，**这部分未编译验证**，已在 `docs/优化说明.md` 标为 P0 待真机回归。

## 最终落地的设计
界面只在权威快照版本号变化时重建节点，网络状态标签独立周期刷新；状态快照仍只来自 `RoomController`，界面不写规则状态。
