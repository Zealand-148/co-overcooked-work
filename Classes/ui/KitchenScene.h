#ifndef STOVE_SQUAD_CLASSES_UI_KITCHEN_SCENE_H_
#define STOVE_SQUAD_CLASSES_UI_KITCHEN_SCENE_H_

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "net/LanTransport.h"
#include "ui/KitchenBoard.h"

namespace kitchen::ui {

enum class PlayMode { Solo, Host, Guest };

// 场景负责生命周期和输入编排。单人/房主把命令交给本地房间，伙伴走 TCP，
// 三种模式最后都只读 GameSnapshot，不直接拿到 GameSession 的可写对象。
class KitchenScene : public cocos2d::Scene {
 public:
  static cocos2d::Scene* Create(LevelId level, bool coop,
                                const std::vector<RecipeId>& menu = {},
                                const std::string& host = "",
                                bool reconnect = false);
  bool init() override;
  void onExit() override;
  void update(float delta_seconds) override;
  void PauseFromLifecycle();

 private:
  using Key = cocos2d::EventKeyboard::KeyCode;
  void StartRuntime();
  void ConnectGuest();
  void BuildInterface();
  void BuildMissionCard(const KitchenLevel& level);
  void RefreshMission(const GameSnapshot& state);
  void BindInput();
  bool CanPlay() const;
  void ResetInput();
  void SetStick(const Vec2& location);
  void ApplyKeys();
  void ChooseStation(int station_id);
  void FollowRoute(float seconds);
  void CancelRoute();
  void RefreshView();
  void RefreshNetworkStatus();
  void RefreshPhaseOverlay();
  void ReturnToMenu();
  void Restart();
  ActionResult Send(const std::string& action, bool flag = false, float x = 0,
                    float y = 0);
  void SendMovement(const Vec2& direction, bool force = false);
  void Notify(const std::string& text);
  void OnServerMessage(const Json& value);
  void OnTransportError(const std::string& error);
  void DrainNetwork(float seconds);

  PlayMode mode_{PlayMode::Solo};
  LevelId requested_level_{LevelId::SunnyKitchen};
  std::vector<RecipeId> requested_menu_;
  std::string host_address_;
  std::string local_ip_;
  std::unique_ptr<RoomController> room_;
  std::optional<GameSnapshot> snapshot_;
  std::optional<Phase> rendered_phase_;
  // 以收到的关卡编号缓存静态蓝图。当前任务是否完成始终取自权威快照。
  std::optional<KitchenLevel> rendered_level_;
  uint64_t last_rendered_revision_{UINT64_MAX};
  uint64_t sequence_{1};
  int player_id_{0};
  bool connected_{true};
  bool connecting_{false};
  float refresh_timer_{0};
  float resend_timer_{0};
  float notice_timer_{0};
  std::string token_;
  std::string error_;
  int latency_ms_{-1};
  float reconnect_seconds_{0};
  bool reconnect_expired_{false};

  // 后台线程只接触队列和线程安全的房间对象。传输层最后声明，析构时先停线程。
  std::mutex queue_mutex_;
  std::deque<Json> network_messages_;
  std::deque<std::string> transport_errors_;

  KitchenBoard board_;
  cocos2d::Node* mission_card_{};
  cocos2d::Node* mission_stamp_node_{};
  cocos2d::DrawNode* mission_stamp_{};
  cocos2d::Label* mission_status_{};
  cocos2d::Node* modal_{};
  cocos2d::Node* connection_{};
  cocos2d::Label* connection_detail_{};
  cocos2d::Label* connection_title_{};
  cocos2d::Label* modal_detail_{};
  cocos2d::Label* revenue_label_{};
  cocos2d::Label* time_label_{};
  cocos2d::Label* role_label_{};
  cocos2d::Label* held_label_{};
  cocos2d::Label* hint_label_{};
  cocos2d::Label* network_label_{};
  cocos2d::Label* event_label_{};
  cocos2d::Label* notice_{};
  Button* lobby_ready_{};
  Button* action_button_{};
  Button* pause_button_{};
  Button* reconnect_button_{};
  cocos2d::DrawNode* stamina_{};
  cocos2d::DrawNode* stick_{};
  Vec2 direction_{Vec2::ZERO};
  int finger_{-1};
  int target_id_{-1};
  std::deque<kitchen::Vec2> route_;
  float route_timeout_{0};
  std::set<Key> keys_;
  Vec2 last_sent_direction_{Vec2::ZERO};
  bool last_sent_sprint_{false};
  LanTransport transport_;
};

}  // namespace kitchen::ui

#endif  // STOVE_SQUAD_CLASSES_UI_KITCHEN_SCENE_H_
