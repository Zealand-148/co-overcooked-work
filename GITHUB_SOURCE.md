# GitHub 源码提交说明

本目录是 `StoveSquad-Tongji/Source` 的干净源码快照，可直接作为 GitHub 仓库的初始内容。

## 已包含

- `Classes/`：C++ 源码
- `Resources/`：游戏资源
- `tests/`：规则测试与 Cocos 场景测试
- `tools/setup_deps.py`：引擎/依赖安装脚本
- `third_party/json.hpp`：nlohmann/json 单头文件
- `proj.android/`、`proj.win32/`、`vs/`、`CMakeLists.txt`：平台工程与构建入口
- `docs/`：项目文档、答辩指南、美术来源、版本变化、截图
- `ai-logs/`：AI 使用记录
- `团队分工/`：三人任务拆分
- `licenses/`：第三方许可
- `.gitignore`、`.gitattributes`、`README.md`
- `2026年程序设计范式期末项目说明.pdf`：课程说明（按团队 Git 规范保留）

## 未包含

- `Windows/StoveSquad.exe`、`glew32.dll`、`zlib1.dll`
- `Android/StoveSquad-debug.apk`
- `offline/` 下的引擎和预编译库压缩包
- `third_party/cocos2d-x/`（用 `tools/setup_deps.py` 安装）
- `build*/`、`Save/`、`.vs/`、`*.user`、`*.apk`、`*.exe`

可执行文件、APK 和离线引擎包建议放到 GitHub Release，或保留在课程交付包中。

## 上传步骤

```bash
cd StoveSquad-Tongji-GitHub
git init -b main
git add .
git commit -m "chore: import StoveSquad-Tongji campus edition source"
git remote add origin <你的 GitHub 仓库地址>
git push -u origin main
```

如果课程要求保留团队真实提交历史，请把本目录内容推送到**团队原仓库**，不要新建一个没有历史的新仓库；如果必须新建仓库，请在 README 或提交说明中写明“整理后的源码快照”。

## 上传前检查

- [ ] `git status` 里没有 `build*/`、`Save/`、`*.apk`、`*.exe`
- [ ] `third_party/cocos2d-x/` 没有被加入
- [ ] 规则测试已通过：`178 assertions passed`
- [ ] 场景测试日志 `docs/screens/scenes.txt` 与版本匹配
- [ ] 桌面窗口可拖动放大/最大化，F11 可切换全屏，结算显示最佳成绩/新纪录
- [ ] 如果改了共享头文件或协议，已同步 `docs/项目文档.md`
- [ ] `README.md` 中“GitHub 源码仓库说明”和 Release 链接按实际情况更新

## 备注

- 本目录没有初始化 `.git`，以免覆盖团队原有历史。
- 当前版本从旧版三风格/3D 版重构为同济校园食堂版，变化见 `docs/版本变化.md`。
- 本目录的 `README.md` 已针对源码仓库补充说明：Release 才有可执行文件和离线引擎包。
