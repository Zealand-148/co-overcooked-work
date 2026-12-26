#pragma once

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
    static void PlaySnapshotDelta(const GameSnapshot* before, const GameSnapshot& after);
    static void UpdateLoops(const GameSnapshot& snapshot);
    static void StopLoops();
};

}  // namespace kitchen::ui
