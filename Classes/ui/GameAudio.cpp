#include "ui/GameAudio.h"

#include <algorithm>
#include <array>
#include <vector>

#include "AudioEngine.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCUserDefault.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

constexpr const char* kUiClick = "audio/ui_click.ogg";
constexpr const char* kPickup = "audio/pickup.ogg";
constexpr const char* kPlace = "audio/place.ogg";
constexpr const char* kPlate = "audio/plate.ogg";
constexpr const char* kChop = "audio/chop.ogg";
constexpr const char* kChopLoop = "audio/chop_loop.ogg";
constexpr const char* kChopDone = "audio/chop_done.ogg";
constexpr const char* kSizzleStart = "audio/sizzle_start.ogg";
constexpr const char* kSizzleLoop = "audio/sizzle_loop.ogg";
constexpr const char* kCookDone = "audio/cook_done.ogg";
constexpr const char* kBurn = "audio/burn.ogg";
constexpr const char* kServe = "audio/serve.ogg";
constexpr const char* kMission = "audio/mission.ogg";
constexpr const char* kTrash = "audio/trash.ogg";
constexpr const char* kError = "audio/error.ogg";
constexpr const char* kPause = "audio/pause.ogg";
constexpr const char* kResume = "audio/resume.ogg";
constexpr const char* kStart = "audio/start.ogg";
constexpr const char* kFinish = "audio/finish.ogg";
constexpr const char* kTimeout = "audio/timeout.ogg";
constexpr const char* kReward = "audio/reward.ogg";
constexpr const char* kBgm = "audio/bgm_school_of_quirks.ogg";

bool initialized_ = false;
bool audio_ok_ = false;
bool music_enabled_ = true;
int chop_loop_ = AudioEngine::INVALID_AUDIO_ID;
int sizzle_loop_ = AudioEngine::INVALID_AUDIO_ID;
int bgm_ = AudioEngine::INVALID_AUDIO_ID;

void PlayOneShot(const char* path, float volume) {
    if (!audio_ok_) return;
    AudioEngine::play2d(path, false, volume);
}

// 每个成功动作都叠一声很短的奖励提示；失败、烧焦和超时只给负向提示。
void PlayAction(const char* path, float volume) {
    PlayOneShot(path, volume);
    PlayOneShot(kReward, 0.14F);
}

void StopLoop(int& id) {
    if (id != AudioEngine::INVALID_AUDIO_ID) {
        AudioEngine::stop(id);
        id = AudioEngine::INVALID_AUDIO_ID;
    }
}

void StartMusic() {
    if (!audio_ok_ || !music_enabled_ || bgm_ != AudioEngine::INVALID_AUDIO_ID) return;
    bgm_ = AudioEngine::play2d(kBgm, true, 0.20F);
}

void StopMusic() {
    if (bgm_ != AudioEngine::INVALID_AUDIO_ID) {
        AudioEngine::stop(bgm_);
        bgm_ = AudioEngine::INVALID_AUDIO_ID;
    }
}

bool HasProcessing(const GameSnapshot& snapshot, StationType type) {
    if (snapshot.phase != Phase::Playing) return false;
    return std::any_of(snapshot.stations.begin(), snapshot.stations.end(),
                       [type](const Station& station) {
                           return station.type == type && station.IsProcessing();
                       });
}

// 事件日志是有界队列。找旧日志后缀与新日志前缀的最长重合，避免把整段历史重新播一遍。
size_t NewEventStart(const std::vector<std::string>& before, const std::vector<std::string>& after) {
    const size_t limit = std::min(before.size(), after.size());
    for (size_t overlap = limit; overlap > 0; --overlap) {
        bool same = true;
        for (size_t i = 0; i < overlap; ++i) {
            if (before[before.size() - overlap + i] != after[i]) {
                same = false;
                break;
            }
        }
        if (same) return overlap;
    }
    return 0;
}

}  // namespace

void GameAudio::Init() {
    if (initialized_) return;
    initialized_ = true;
    music_enabled_ = UserDefault::getInstance()->getBoolForKey("audio_music_enabled", true);
    // Windows OpenAL 设备必须在 Director 销毁调度器前释放。
    Director::getInstance()->getEventDispatcher()->addCustomEventListener(Director::EVENT_RESET,
        [](EventCustom*) { GameAudio::Shutdown(); });
    audio_ok_ = AudioEngine::lazyInit();
    if (!audio_ok_) return;
    for (const char* path : {kUiClick, kPickup, kPlace, kPlate, kChop, kChopLoop, kChopDone,
                             kSizzleStart, kSizzleLoop, kCookDone, kBurn, kServe, kMission,
                             kTrash, kError, kPause, kResume, kStart, kFinish, kTimeout,
                             kReward, kBgm}) {
        AudioEngine::preload(path);
    }
    StartMusic();
}

void GameAudio::Shutdown() {
    if (!initialized_) return;
    StopLoops();
    StopMusic();
    if (audio_ok_) {
        AudioEngine::stopAll();
        AudioEngine::end();
    }
    initialized_ = false;
    audio_ok_ = false;
}

void GameAudio::PlayUiClick() {
    PlayOneShot(kUiClick, 0.28F);
}

void GameAudio::PlayError() {
    PlayOneShot(kError, 0.32F);
}

void GameAudio::PlayEvent(const std::string& event) {
    const auto has = [&event](const char* text) { return event.find(text) != std::string::npos; };
    if (has("已清空手中物品")) {
        PlayAction(kTrash, 0.36F);
    } else if (has("交付订单")) {
        PlayAction(kServe, 0.52F);
    } else if (has("已合并食材")) {
        PlayAction(kPlate, 0.40F);
    } else if (has("取走装盘台上的物品") || has("物品已放到装盘台")) {
        PlayAction(kPlate, 0.34F);
    } else if (has("开始调饮") || has("已暂存") || has("已放回") || has("已归还") || has("交换物品")) {
        PlayAction(kPlace, 0.32F);
    } else if (has("从备料台取回") || has("接到订单")) {
        PlayAction(kPickup, 0.34F);
    } else if (has("取出一个空餐盘")) {
        PlayAction(kPlate, 0.32F);
    } else if (has("取走") || has("取出")) {
        PlayAction(kPickup, 0.34F);
    } else if (has("开始切菜") || has("开始切面") || has("开始切块") ||
               has("开始拍松") || has("开始改刀") || has("开始剁段")) {
        PlayAction(kChop, 0.38F);
    } else if (has("切菜完成") || has("切面完成") || has("切块完成") ||
               has("拍松完成") || has("改刀完成") || has("剁段完成")) {
        PlayAction(kChopDone, 0.42F);
    } else if (has("开始煎制") || has("开始烘焙") || has("开始炸") || has("开始合炒") || has("开始炒面")) {
        PlayAction(kSizzleStart, 0.36F);
    } else if (has("已放入") || has("开始")) {
        PlayAction(kPlace, 0.32F);
    } else if (has("完成：")) {
        PlayAction(kCookDone, 0.42F);
    } else if (has("食物烧焦了")) {
        PlayOneShot(kBurn, 0.42F);
    } else if (has("已超时")) {
        PlayOneShot(kTimeout, 0.36F);
    }
}

void GameAudio::PlaySnapshotDelta(const GameSnapshot* before, const GameSnapshot& after) {
    if (before != nullptr) {
        if (before->phase != after.phase) {
            if (after.phase == Phase::Playing && before->phase == Phase::Lobby) {
                PlayOneShot(kStart, 0.48F);
            } else if (after.phase == Phase::Paused) {
                PlayOneShot(kPause, 0.34F);
            } else if (after.phase == Phase::Playing && before->phase == Phase::Paused) {
                PlayOneShot(kResume, 0.34F);
            } else if (after.phase == Phase::Finished) {
                PlayOneShot(kFinish, 0.50F);
            }
        }
        if (!before->mission_completed && after.mission_completed) {
            PlayOneShot(kMission, 0.54F);
        }
        const size_t start = NewEventStart(before->event_log, after.event_log);
        const size_t first = after.event_log.size() > start + 4 ? after.event_log.size() - 4 : start;
        for (size_t i = first; i < after.event_log.size(); ++i) {
            PlayEvent(after.event_log[i]);
        }
    }
    UpdateLoops(after);
}

void GameAudio::UpdateLoops(const GameSnapshot& snapshot) {
    if (!audio_ok_) return;
    const bool chopping = HasProcessing(snapshot, StationType::CuttingBoard);
    const bool sizzling = HasProcessing(snapshot, StationType::Stove) ||
        HasProcessing(snapshot, StationType::Wok) || HasProcessing(snapshot, StationType::Fryer);

    if (chopping && chop_loop_ == AudioEngine::INVALID_AUDIO_ID) {
        chop_loop_ = AudioEngine::play2d(kChopLoop, true, 0.28F);
    } else if (!chopping) {
        StopLoop(chop_loop_);
    }
    if (sizzling && sizzle_loop_ == AudioEngine::INVALID_AUDIO_ID) {
        sizzle_loop_ = AudioEngine::play2d(kSizzleLoop, true, 0.30F);
    } else if (!sizzling) {
        StopLoop(sizzle_loop_);
    }
}

void GameAudio::StopLoops() {
    StopLoop(chop_loop_);
    StopLoop(sizzle_loop_);
}

bool GameAudio::MusicEnabled() {
    return music_enabled_;
}

void GameAudio::SetMusicEnabled(bool enabled) {
    music_enabled_ = enabled;
    auto* prefs = UserDefault::getInstance();
    prefs->setBoolForKey("audio_music_enabled", enabled);
    prefs->flush();
    if (enabled) {
        StartMusic();
    } else {
        StopMusic();
    }
    Director::getInstance()->getEventDispatcher()->dispatchCustomEvent(kMusicChanged);
}

void GameAudio::ToggleMusic() {
    SetMusicEnabled(!music_enabled_);
}

void GameAudio::PauseMusic() {
    if (bgm_ != AudioEngine::INVALID_AUDIO_ID) AudioEngine::pause(bgm_);
}

void GameAudio::ResumeMusic() {
    if (music_enabled_ && bgm_ != AudioEngine::INVALID_AUDIO_ID) AudioEngine::resume(bgm_);
}

}  // namespace kitchen::ui
