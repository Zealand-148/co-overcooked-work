# 2026-12-17 联机测试竞态修复与重开回归断言

## 对应代码
- `tests/GameTests.cpp`（`TestLanTransport`、`TestProtocolAndRoomConcurrency`）

## 我提的问题
审查 `kitchen-lan`，指出后续优化方向，并验证改动。

## AI 给了什么
发现 `TestLanTransport` 偶发失败，定位到三处测试同步问题：等 ack 的循环在持有 `messages_mutex` 时 `sleep_for`，挡住网络线程投递；`restored` 用普通 `bool` 跨线程读写；`client.Stop()` 后立刻重连，房主可能还没观察到断线。给出修复：sleep 移到锁外、`restored` 改 `std::atomic<bool>`、重连前轮询房主快照等 `players[1].connected == false`。

## 我改了什么 / 为什么不直接用
- 确认协议与传输层本身没有问题，只改测试代码，未改 `LanTransport`/`Protocol`。
- 新增的重开断言最初用 sequence 5/6/7 失败，排查发现并发测试的 worker 已用到更大的序号，改为 1000/1001/1002 后通过。
- 用 MSVC x64 重新编译后连续运行 20 次，20/20 通过，`75 assertions passed`（原 67 项）。

## 最终落地的设计
测试等待网络线程投递时不再持锁睡眠；跨线程标志用原子类型；令牌重连前先等房主确认席位离线；新增重开版本号与再开局断言。
