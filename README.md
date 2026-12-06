# co-overcooked-work

> 《程序设计范式》2026 期末项目 —— 限时餐厅（Overcooked 风格）
> Cocos2d-x 3.17.2 · C++ · 三人团队

一个俯视角厨房协作游戏：按订单取食材、加工、装盘、交付，在限时内达到目标分数。

---

## 一、开发环境

| 项 | 版本 / 说明 |
|---|---|
| 操作系统 | Windows 10 / 11 x64 |
| 编译器 | Visual Studio 2019（v142）或 2022（v143） |
| 引擎 | **Cocos2d-x 3.17.2**（不提交进仓库，见下文） |
| 语言标准 | C++17 |
| 构建 | `proj.win32/*.sln` 或 CMake |
| Git | 2.30+ |

### 引擎放在哪

引擎**不进仓库**（体积 1–2 GB，超过 GitHub 单文件限制）。每个人本地下载后放在**仓库同级**目录：

```
D:\编程\
├── cocos2d-x-3.17.2\        ← 引擎放这里（同级，不在仓库内）
└── co-overcooked-work\      ← 本仓库
```

下载：<https://www.cocos.com/cocos2dx> 或 GitHub Releases 的 `cocos2d-x-3.17.2.zip`。

---

## 二、构建步骤

### 方式 A：Visual Studio（推荐）

1. 用 VS 打开 `proj.win32/co-overcooked-work.sln`
2. 配置选 `Debug` / `Release`，平台选 `Win32` 或 `x64`
3. `Ctrl+Shift+B` 生成
4. 输出在 `bin\Debug\` 或 `bin\Release\`

### 方式 B：CMake（W1 补齐）

`CMakeLists.txt` 尚未建立，W1 骨架阶段补上，保证"干净机器能构建"这条门禁。

---

## 三、启动方式

双击 `bin\Release\co-overcooked-work.exe`，或在 VS 中 `F5`。

**注意**：exe 依赖同目录下的 `Resources\` 与 Cocos 运行库，移动 exe 时整个输出目录一起移动。

---

## 四、操作说明

| 按键 | 功能 |
|---|---|
| `W A S D` / 方向键 | 移动 |
| `E` / `空格` | 交互（取食材、放下、切菜、装盘） |
| `Esc` | 暂停 / 继续 |
| `R` | 重开本局 |

> 待 W2 核心玩法闭环后按实际实现更新本表。

---

## 五、目录结构

```
co-overcooked-work/
├── Classes/
│   ├── core/        游戏逻辑内核（禁止 include 任何 cocos 头文件）
│   ├── scenes/      场景与场景切换
│   ├── ui/          HUD、菜单、订单面板
│   └── data/        数据表、菜品规则、关卡配置加载
├── Resources/       图片、音频、字体、配置表
├── docs/            设计文档与协作规范
├── ai-logs/         AI 对话记录（按成员分目录）
├── proj.win32/      Visual Studio 工程（W1 创建）
└── CMakeLists.txt   （W1 创建）
```

**铁律**：`Classes/core/` 不许 `#include "cocos2d.h"`。游戏逻辑必须能脱离引擎单独编译、单独跑单元测试。

---

## 六、协作

见 [docs/08-Git协作规范.md](docs/08-Git协作规范.md)。三条底线：

1. 每天开工 `git pull --rebase`，收工 `git push`
2. 不直接 push `main`，走分支 + PR
3. 提交信息带 `[ai]` 标记（凡 AI 生成代码）

---

## 七、AI 使用声明

本项目使用 AI 辅助生成部分代码。按课程要求：

- 所有 AI 对话记录存放于 `ai-logs/<成员名>/`
- 提交信息中标注 `[ai]`
- 项目文档中注明对应文件或模块

详见 [ai-logs/README.md](ai-logs/README.md)。

---

## 八、第三方资源

| 资源 | 来源 | 许可 |
|---|---|---|
| Cocos2d-x 3.17.2 | cocos2d-x.org | MIT |
| （待补充） | | |
