# 2026-12-18 JSON 嵌套深度限制与栈溢出防护

## 对应代码
- `Classes/net/Protocol.h`（新增 `kMaxJsonNestingDepth = 32`）
- `Classes/net/Protocol.cpp`（`CheckNestingDepth`、`DecodeMessage`）
- `tests/GameTests.cpp`（新增 2 条断言）

## 我提的问题
继续做一轮审查：`DecodeMessage` 的报文上限是 128 KiB，但解析器对嵌套深度有没有限制？畸形报文能不能让房主或伙伴进程崩溃？

## AI 给了什么
1. 用 `_incoming/depth_probe.cpp` 编译独立探针实测：深度 20000 的 40 KB 报文被接受；深度 60000 的 120 KB 报文让进程以 `0xC00000FD`（栈溢出，退出码 -1073741571）退出，不是可捕获异常。
2. 原因：`nlohmann::json` 的 `accept`/`parse`/`dump`/析构都是递归的，原代码只有 `kMaxPacketBytes` 大小上限，没有深度上限。
3. 建议在解析前做线性扫描，限制容器嵌套层数。

## 我改了什么 / 为什么不直接用
- 上限取 `kMaxJsonNestingDepth = 32`：合法消息最深只有「对象→数组→对象」几层，32 留足余量。
- 扫描必须区分字符串内外并处理反斜杠转义，否则名字里带 `[` 的合法报文会被误拒；专门加了一条 200 个 `[` 的字符串用例。
- 顺序很关键：必须在 `Json::accept` 之前扫描，因为 `accept` 本身也是递归的；最初版本把扫描放在 `accept` 后面，已改为先扫描。
- 只改协议解码，不动帧格式、协议版本和合法消息内容。

## 最终落地的设计
`DecodeMessage` 先检查长度上限，再 `CheckNestingDepth` 扫描字节（字符串内/转义忽略），最后才 `Json::accept` + `Json::parse`；超过 32 层抛 `std::invalid_argument`。断言从 87 增至 89，连续 10 次全过；修复后探针在深度 32 起全部被拒。
