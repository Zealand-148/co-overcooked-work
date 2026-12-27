#ifndef STOVE_SQUAD_CLASSES_UI_GAME_AUDIO_H_
#define STOVE_SQUAD_CLASSES_UI_GAME_AUDIO_H_

#include <string>

#include "net/Protocol.h"

namespace kitchen::ui {

// 声音只消费快照和事件文本，不参与规则判定。音频失败时游戏仍可继续运行。
class GameAudio {
 public:
  static void Init();
  static void Shutdown();

  static void PlayUiClick();
  static void PlayError();
  static void PlayEvent(const std::string& event);
  static void PlaySnapshotDelta(const GameSnapshot* before,
                                const GameSnapshot& after);
  static void UpdateLoops(const GameSnapshot& snapshot);
  static void StopLoops();

  // 背景音乐是本地偏好：默认开启，选择会写入 UserDefault，不进入协议。
  static bool MusicEnabled();
  static void SetMusicEnabled(bool enabled);
  static void ToggleMusic();
  static constexpr const char* kMusicChanged = "kitchen.music.changed";
  static void PauseMusic();
  static void ResumeMusic();
};

}  // namespace kitchen::ui

#endif  // STOVE_SQUAD_CLASSES_UI_GAME_AUDIO_H_
