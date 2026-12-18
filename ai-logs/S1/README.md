# S1 —— 规则内核与联机权威

> 负责 `Classes/core/` 与 `Classes/net/`：实体、状态机、工位体系、订单、单一时钟、关卡加载、协议、房间与传输。

## 我的 AI 记录

| 日期 | 主题 | 对应代码 |
|---|---|---|
| 2026-12-18 | JSON 嵌套深度限制（防解析栈溢出） | `Classes/net/Protocol.h`、`Classes/net/Protocol.cpp`、`tests/GameTests.cpp` |
| 2026-12-18 | 断线倒计时 + 订单 ID/分数校验 | `Classes/core/GameTypes.h`、`Classes/net/Protocol.cpp`、`Classes/ui/KitchenScene.*`、`tests/GameTests.cpp` |
| 2026-12-18 | 动态端口 + 锁外编码 + 大厅标题修正 | `Classes/net/LanTransport.*`、`Classes/ui/KitchenScene.cpp`、`tests/GameTests.cpp` |
| 2026-12-18 | 重连续号 + 快照校验加固 | `Classes/net/RoomController.*`、`Classes/net/LanTransport.cpp`、`Classes/net/Protocol.cpp`、`Classes/ui/KitchenScene.*` |
| 2026-12-17 | 重开 revision 回退修复 + 快照缓存复用 | `Classes/core/GameSession.cpp`、`Classes/net/RoomController.*` |
| （示例）2026-12-08 | 工位基类与继承体系 | `Classes/core/GameTypes.h` |

命名：`YYYY-MM-DD-<简短英文描述>.md`，模板见 [../TEMPLATE.md](../TEMPLATE.md)。

## 提交信息约定

```
feat(core): <做了什么> [ai]
feat(net): <做了什么> [ai]
test(net): <补了什么用例>
```

## 我负责的范围

- 能改：`Classes/core/` 全部、`Classes/net/` 全部
- 能读不能改：`Classes/ui/`、`tests/`、`docs/`
- 共享头文件：每周一一起定，定完当周冻结；改协议字段前先同步 S2、S3

## 边界提醒

规则层不知道网络与界面的存在；`RoomController` 是网络线程与 Cocos 主线程之间唯一加锁边界。
`GameSession::Reset()` 现在会 `++revision_` 而不是清零，任何新代码都不得让 revision 回退。
