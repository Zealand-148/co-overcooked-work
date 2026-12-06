# C++ 特性选型与通用架构设计（两项目共用）

> 说明第 5 节要求：**合理使用至少 3 项 C++ 特性，并在文档中注明使用场景，说明为什么用、解决了什么设计问题。**
> 可选范围：STL 容器、迭代器、类与多态、模板、异常处理、函数或运算符重载、更新标准的语言特性。
>
> 本文给出**两套选型方案**（餐厅版 / 杀戮尖塔版），并说明每项的"为什么"——答辩时被问到的就是"为什么"，不是"用了没有"。

---

## 一、选型原则

1. **特性必须解决真实的设计问题**，不能为了凑数而用。评审看得出"这里为什么非要用模板"。
2. **至少一项要能体现"更新标准的语言特性"**（C++11/14/17），因为这一条最能体现"掌握现代 C++"。
3. **三项里最好有一项是"结构性"的**（多态/模板），一项是"安全性"的（异常/RAII/smart pointer），一项是"数据表达"的（STL/optional/variant）。
4. 每项都要能回答三个问题：**用在哪 → 为什么用它 → 不用它会怎样**。

---

## 二、方案 A：限时餐厅（推荐 5 项）

| # | 特性 | 用在哪 | 为什么用它 | 不用会怎样 |
|---|---|---|---|---|
| **A1** | **类与多态（抽象基类 + 纯虚函数）** | `Station` 抽象基类，7 个工位子类（取料箱/切配台/灶台/盘堆/出餐口/垃圾桶/台面） | 每个工位的交互行为**本质不同**：切配是"改变食材状态"，灶台是"启动计时器并可能烧焦"，出餐口是"验证订单并结算"。用虚函数 `InteractionResult interact(Actor&)` 让调用方（`Level`）只写一行 `station->interact(actor)` | 会退化成一个 `switch(stationType)` 巨函数，每加工位就要改这个函数，**违反开闭原则**，而且答辩时无法回答"加一个油炸锅改哪" |
| **A2** | **`std::unique_ptr` + `std::vector` 组合（RAII）** | `Level` 持有 `std::vector<std::unique_ptr<Station>>`；`Actor` 持有 `std::optional<Item>` | 工位是**独占所有权**的多态对象，`unique_ptr` 表达"我拥有且唯一"，`vector` 提供连续遍历。析构自动、无泄漏 | 裸指针 + `new/delete` 要手写析构，异常路径会漏；`shared_ptr` 语义过强（工位不该被共享），且引用计数有开销 |
| **A3** | **`std::optional<T>`（C++17）** | `Actor::heldItem()` 返回 `std::optional<Item>`；`RecipeMatcher::match()` 返回 `std::optional<RecipeId>` | "手上有/没有东西"、"盘面匹配到/没匹配到"是**天然的可选值**。用 `optional` 让"空"成为类型的一部分 | 用 `Item*` 返回 `nullptr` 要靠文档约定；用 `bool hasItem + Item item` 会出现"有 item 但 hasItem=false"的非法状态 |
| **A4** | **异常处理（自定义异常类）** | `data/` 加载层抛 `LevelParseError : std::runtime_error`，`main`/`BootScene` 捕获并显示错误场景 | 数据表是**外部输入**，格式错必须能被发现并给出**具体文件+字段**的报错，而不是崩溃或静默用默认值 | 返回错误码要层层传递；`assert` 在 Release 下被裁掉；直接崩会让人以为是程序 bug 而不是数据 bug |
| **A5** | **函数对象 / `std::function` 回调（观察者）** | `EventBus` 的订阅表：`std::unordered_map<EventType, std::vector<std::function<void(const Event&)>>>` | 逻辑层产生事件（"订单完成""食材烧焦"），表现层订阅。**逻辑层不需要知道 UI 存在** | 逻辑层直接 `#include "HudLayer.h"` 并调用它 → 双向耦合，core 无法脱离引擎单测 |
| A6（备选） | `enum class` + 位运算 | `ProcessState`：`Raw=1<<0, Chopped=1<<1, Cooked=1<<2, Burnt=1<<3` | 食材可以**同时**是"已切且已烤"，位标记天然表达组合状态 | 用线性枚举 `Raw/Chopped/Cooked/Burnt` 会强迫"切过的不能再烤"，与玩法冲突 |
| A7（备选） | 运算符重载 | `Vec2i operator+(Vec2i, Dir)`、`operator==` | 网格坐标运算可读性 | 到处写 `{x+dx, y+dy}` |

**餐厅推荐组合：A1 + A2 + A3 + A4 + A5**（五项，覆盖多态/RAII/现代特性/异常/回调）

---

## 三、方案 B：杀戮尖塔（推荐 6 项）

| # | 特性 | 用在哪 | 为什么用它 | 不用会怎样 |
|---|---|---|---|---|
| **B1** | **类与多态（三层体系）** | `Effect` 抽象 + `DamageEffect/BlockEffect/PoisonEffect/...`；`Card` 抽象 + `AttackCard/SkillCard/PowerCard`；`Intent` 抽象 + `AttackIntent/BuffIntent/...` | 卡牌游戏的核心就是"一堆行为不同但接口相同的对象"。`Effect::apply(CombatContext&)` 让"造成 6 点伤害并施加 2 层中毒"变成**两个 Effect 对象的组合** | 会变成 `switch(cardId)` 的千行巨函数，加卡必改核心，且无法数据驱动 |
| **B2** | **`std::unique_ptr` 多态容器 + `std::vector`** | `std::vector<std::unique_ptr<Effect>>` 作为卡牌的效果列表；`std::vector<std::unique_ptr<Card>>` 作为牌堆 | 效果是独占的多态对象；牌堆需要频繁移动/洗牌，`vector` 连续存储最优 | 裸指针泄漏；`shared_ptr` 语义错（一张牌只属于一个牌堆） |
| **B3** | **`std::variant` + `std::visit`（C++17）** | `EffectParam`：`std::variant<int, StatusType, DamageType, TargetSelector>`；或工位/意图的载荷 | 效果参数类型不定（有时是数值，有时是状态类型），`variant` 提供**类型安全的联合体** | 用 `void*` 完全失去类型安全；用继承层次为一个 int 参数建类太重 |
| **B4** | **模板 + `std::function`（事件/钩子表）** | `HookRegistry`：`template<typename E> void on(HookPoint, std::function<void(const E&)>)`；`EventBus<Event>` | 遗物要在"战斗开始/出牌/回合结束/受伤"四个时机插入逻辑，**钩子表**是标准解法；模板让每种事件的回调签名类型安全 | 每个时机写一个 `std::vector<Relic*>` 并手写 `if (relic->type == X)` → 遗物逻辑散落，加遗物要改多处 |
| **B5** | **异常处理（自定义异常）** | `CardDataError : std::runtime_error`（数据表错）、`ProtocolError`（联机消息非法） | 数据与网络都是**外部输入**，必须可诊断；联机时非法消息要能断开而不是崩 | 错误码层层传递；崩溃无法定位是哪个 json 字段 |
| **B6** | **STL 算法 + 迭代器** | `std::stable_sort` 排手牌、`std::remove_if` 清理死亡敌人、`std::find_if` 找目标、`std::shuffle` + 自定义 `Rng` | 牌堆/敌人列表的增删查排是高频操作；`stable_sort` 保证同费卡顺序稳定 | 手写循环易错，且无法体现"会用 STL" |
| B7（备选） | 运算符重载 | `Damage operator+(Damage, int)`、`operator<<` 打日志 | 伤害计算可读 | |
| B8（备选） | `std::optional` | `findTarget()` 返回 `optional<EntityId>` | 目标可能不存在 | |

**杀戮尖塔推荐组合：B1 + B2 + B3 + B4 + B5 + B6**（六项，且 B3/B4 是明显高于课程要求的亮点）

---

## 四、"3 项"之外还值得提的（不加权，但答辩加分）

| 点 | 说明 |
|---|---|
| **const 正确性** | 说明第 5 节第 2 条明确要求"适当使用 const"。`Station::interact` 非 const，`Station::canInteract` const；`Level::stations() const` 返回 `const&` |
| **C++ 风格类型转换** | 说明明确要求。用 `static_cast`/`dynamic_cast` 而非 C 风格；`dynamic_cast` 在事件分发里用一次即可 |
| **RAII 与作用域** | 资源加载用 RAII 包装，异常安全 |
| **移动语义** | 牌堆洗牌时 `std::move` 减少拷贝 |
| **`[[nodiscard]]`** | 标记 `interact()` 的返回值不可忽略（C++17） |

---

## 五、通用架构分层（答辩图）

```
        ┌────────────────────────────────────────────┐
        │  app/     场景与入口                        │
        │  （唯一持有 cocos2d::Scene 的地方）          │
        └───────────────┬────────────────────────────┘
                        │ 构造 / 驱动 tick
        ┌───────────────▼────────────────────────────┐
        │  view/    表现层                            │
        │  ★只读 core 状态  ★只发 Command            │
        │  ★通过 EventBus 被动刷新                    │
        └───────────────┬────────────────────────────┘
                        │ 单向依赖（view → core）
        ┌───────────────▼────────────────────────────┐
        │  core/    纯逻辑（零引擎依赖）★可单测★      │
        │  实体 / 规则 / 状态机 / 事件 / 命令          │
        └───────────────┬────────────────────────────┘
                        │ 只依赖标准库
        ┌───────────────▼────────────────────────────┐
        │  data/    数据与加载                        │
        │  JSON 表 + 校验 + 异常                      │
        └────────────────────────────────────────────┘
```

**三条依赖规则（答辩必说）：**

1. **core 不依赖 view，也不依赖 cocos2d。** 这是"能单测"和"能换 UI"的前提。
2. **view 单向依赖 core。** view 读 core 的状态、把输入翻译成 `Command` 交给 core；core 通过 `EventBus` 通知 view。**禁止 view 直接改 core 的内部字段。**
3. **data 只被 core/app 读取，不反向依赖。** 数据表是"配置"，不是"代码"。

---

## 六、`core/` 可单测性验证清单（自检用）

写完 `core/` 后，做这个检查：**在一个空的 `main.cpp` 里，不 `#include <cocos2d.h>`，只 include core 的头文件，能否编译通过并跑通一个完整流程？**

```cpp
// 伪代码：这是"能单测"的证明
#include "core/Level.h"
#include "core/stations/ChoppingStation.h"
int main() {
    Level level = Level::fromJson("levels/a.json");
    Actor& a = level.actor();
    a.moveTo({3,4});
    auto* st = level.stationAt({3,4});
    auto r = st->interact(a);   // 不启动窗口、不加载贴图
    assert(r.ok());
}
```

如果这一步做不到，说明 `core/` 里混进了引擎依赖，**加分项第 2 条（可运行单元测试）就拿不到**，必须重构。

---

## 七、代码规范落地（对应说明第 5 节第 2 条）

| 项 | 做法 |
|---|---|
| 格式 | `.clang-format` 基于 Google Style，`clang-format -i` 全量格式化；提交前 pre-commit 钩子（可选） |
| 命名 | 类 `PascalCase`，函数 `PascalCase`（Google 风格）或 `camelCase`（需统一，二选一），成员变量 `snake_case_`，常量 `kPascalCase` |
| 头文件 | `#pragma once` 或 include guard（统一），include 顺序：对应头 → C 标准 → C++ 标准 → 第三方 → 本项目 |
| const | 能加就加；getter 一律 const；传参用 `const&` |
| 类型转换 | 禁用 C 风格；`static_cast` 为主，`dynamic_cast` 仅事件分发 |
| 注释 | 复杂规则处写"为什么"而非"是什么"；每个工位/效果的规则写清楚 |
| 魔法数 | 全部进 `CombatRules` / `GameConfig` 常量 |
