# Git 协作规范

> 三人小项目，规则越少越好，但下面这些是底线。

---

## 一、一次性配置（每人 clone 后第一件事）

```bash
git config user.name  "你的名字"
git config user.email "你的GitHub邮箱"
```

**必须是本人的 GitHub 账号邮箱**，否则提交记录挂不到你头上，课程核查个人贡献时算不到。

推荐开自动换行修正（配合仓库里的 `.gitattributes`）：

```bash
git config --global core.autocrlf false
git config --global pull.rebase true
```

---

## 二、分支模型

```
main                 ← 永远可编译、可运行。受保护，不直接 push
├── feat/s1-timer    ← 功能分支，一人一条，按需新建
├── feat/s2-render
└── fix/s3-order-bug
```

| 前缀 | 用途 | 例 |
|---|---|---|
| `feat/` | 新功能 | `feat/s1-workstation` |
| `fix/` | 修 bug | `fix/s2-pause-freeze` |
| `docs/` | 只改文档 | `docs/git-guide` |
| `chore/` | 构建、配置 | `chore/cmake-setup` |

分支名格式：`<前缀>/<成员号>-<简短英文描述>`，全小写、连字符分隔。

**生命周期**：一条分支不超过 3 天。做完就合，合完就删。

---

## 三、每日节奏

### 早上开工

```bash
git switch main
git pull --rebase
git switch -c feat/s1-timer     # 新任务；接着昨天的活就 git switch feat/s1-timer
```

### 干活中

小步提交，一件事一次提交。不要攒一天再提交一次。

```bash
git add -A
git commit -m "feat(core): 单一时钟冻结所有计时 [ai]"
```

### 收工

```bash
git push -u origin feat/s1-timer
```

**不要让未推送的提交过夜**——硬盘坏了就是全组的损失。

### 合回 main

```bash
git switch main
git pull --rebase
git merge --no-ff feat/s1-timer
git push
```

或者走 GitHub 网页开 PR，让另一个人点 Approve。**推荐 PR**，答辩时提交记录和 review 记录都是加分素材。

---

## 四、提交信息规范

```
<类型>(<范围>): <一句话说清做了什么> [ai]
```

| 类型 | 含义 |
|---|---|
| `feat` | 新功能 |
| `fix` | 修 bug |
| `refactor` | 重构，行为不变 |
| `docs` | 文档 |
| `test` | 测试 |
| `chore` | 构建、依赖、配置 |

范围用模块名：`core` / `scenes` / `ui` / `data` / `build`。

示例：

```
feat(core): 工位基类与切菜工位继承体系 [ai]
fix(core): 暂停时订单倒计时仍在走
refactor(ui): 订单面板拆成独立 Widget
docs(readme): 补充构建步骤
test(core): 补充烧焦判定边界用例
```

**凡 AI 生成或 AI 大改的代码，提交信息末尾加 `[ai]`。** 这是课程硬性要求，也是答辩时的保护伞——标注了是"用了 AI 但理解了"，不标注被查出来是"隐瞒"。

---

## 五、文件所有权（防冲突的根本）

冲突不是靠勤 pull 解决的，是靠**没人改同一个文件**解决的。

| 成员 | 独占目录 | 可以读，不要改 |
|---|---|---|
| S1 内核与架构 | `Classes/core/` | 其它全部 |
| S2 表现与交互 | `Classes/scenes/`、`Classes/ui/` | 其它全部 |
| S3 数据与质量 | `Classes/data/`、`Resources/config/` | 其它全部 |

**共享头文件**（跨模块接口）每周一 30 分钟一起改，改完当周冻结。要改就提，不要自己动。

`README.md`、`docs/`、`CMakeLists.txt`、`.gitignore` 属于公共文件，改动前在群里说一声。

---

## 六、冲突了怎么办

```bash
git pull --rebase        # 冲突时停下
git status               # 看哪些文件冲突
```

打开冲突文件，找 `<<<<<<<` / `=======` / `>>>>>>>` 三段：

```
<<<<<<< HEAD
你的版本
=======
别人的版本
>>>>>>> origin/main
```

改成最终想要的代码（**两个都留、都改、或删掉其中一个**），删掉所有标记行，然后：

```bash
git add <冲突文件>
git rebase --continue
```

**不要**用 `git checkout --theirs .` 或 `--ours .` 一把梭——那等于把别人的工作扔了。搞不定就停下来在群里问，别硬合。

想放弃这次 rebase 回到原样：

```bash
git rebase --abort
```

---

## 七、绝对不要做的事

| 禁止 | 原因 |
|---|---|
| `git push -f` 到 `main` | 会抹掉别人的提交 |
| 提交 `cocos2d/`、`bin/`、`obj/` | 仓库爆炸，push 被拒 |
| 提交 `.vs/`、`*.user` | 本机 IDE 状态，别人拿到必冲突 |
| 提交 exe / zip | 走 Releases，不进仓库 |
| 用 `git add .` 前不看 `git status` | 容易把垃圾一起提交 |
| 在 `main` 上直接写代码 | 一次失误全组陪葬 |

---

## 八、队友不熟命令行

让他们装 **GitHub Desktop**（<https://desktop.github.com/>）：克隆、拉取、提交、推送都是按钮，冲突会弹窗提示。规矩不变，只是换了界面。

---

## 九、第一次建仓库（仅负责人执行一次）

```bash
git init
git add -A
git commit -m "chore: 初始化项目骨架"
git branch -M main
git remote add origin https://github.com/Zealand-148/co-overcooked-work.git
git push -u origin main
```

然后在 GitHub 网页上：

1. **Settings → Collaborators**：把 S2、S3 加进来（Write 权限）
2. **Settings → Branches → Add branch protection rule**：分支填 `main`，勾选 *Require a pull request before merging*
3. 把仓库地址填进课程的共享文档（含选题、成员学号姓名）
