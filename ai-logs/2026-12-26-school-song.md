# 2026-12-26 校歌替换支持

## 用户需求

> 把背景音乐整成同济大学校歌

## 处理方式

同济大学校歌的词曲和录音通常有版权。项目没有下载、合成或分发官方校歌录音，也没有改写旋律。

代码改为优先读取用户自行放置的经授权文件：

```text
Resources/audio/bgm_tongji.ogg
```

- `GameAudio::StartMusic()` 先检查 `audio/bgm_tongji.ogg` 是否存在；
- 存在则播放该文件；不存在则回退到原创 `audio/bgm_canteen.ogg`；
- 音乐开关、音量、循环、后台暂停逻辑对两者相同；
- 公开 GitHub 仓库和 Release 不包含官方校歌录音。

## 修改

- `Classes/ui/GameAudio.cpp`：增加 `kTongjiBgm`、`FileUtils::isFileExist` 检查和可选预加载。
- `docs/声音设计.md`：增加“校歌替换（可选）”说明。
- `README.md`：说明放入授权文件后会优先播放。
- `docs/版本变化.md`：记录替换机制。

## 验证

- `GameTests`：178 项断言通过。
- `SceneTests`：7 项通过。
- Windows x86 构建成功。
- 没有官方校歌文件时仍使用原创 BGM；放入 `bgm_tongji.ogg` 后由同一套播放逻辑读取。
