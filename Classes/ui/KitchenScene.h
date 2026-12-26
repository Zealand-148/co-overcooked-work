#pragma once

#include <array>
#include <set>
#include <deque>
#include "ui/Chef3D.h"
#include <memory>
#include <mutex>
#include <optional>

#include "net/LanTransport.h"
#include "ui/Widgets.h"

namespace kitchen::ui {

enum class PlayMode { Solo, Host, Guest };

class KitchenScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* Create(LevelId level, bool coop, const std::string& host = "",
                                  bool reconnect = false, bool anniversary = false);
    bool init() override;
    void onExit() override;
    void update(float delta_seconds) override;
    void PauseFromLifecycle();

private:
    void StartRuntime();
    void ConnectGuest();
    void BuildInterface();
    void RebuildMap();
    void ResetInput();
    void UpdateChefs(float dt);
    void UpdateOrders(const GameSnapshot& state);
    void UpdateStations(const GameSnapshot& state, const Player* mine);
    void RefreshView();
    void RefreshNetworkStatus();
    void RefreshConnectionControls();
    void RefreshPhaseOverlay();
    void ReturnToMenu();
    ActionResult Send(const std::string& action, bool flag = false, float x = 0, float y = 0);
    void SendMovement(const cocos2d::Vec2& direction, bool force = false);
    void Notify(const std::string& text);
    void OnServerMessage(const Json& value);
    void OnTransportError(const std::string& error);

    PlayMode mode_{PlayMode::Solo};
    LevelId requested_level_{LevelId::SunnyKitchen};
    std::string host_address_;
    bool use_saved_token_{false};
    std::string local_ip_{"获取中..."};
    std::unique_ptr<RoomController> room_;
    LanTransport transport_;
    std::optional<GameSnapshot> snapshot_;
    std::optional<Phase> rendered_phase_;
    std::optional<LevelId> rendered_level_;
    std::optional<bool> rendered_anniversary_;
    uint64_t last_rendered_revision_{UINT64_MAX};
    uint64_t sequence_{1};
    int player_id_{0};
    bool connected_{true};
    float refresh_timer_{0.0F};
    float resend_timer_{0.0F};
    std::string token_;
    int latency_ms_{-1};
    float reconnect_seconds_{0.0F};
    bool reconnect_expired_{false};

    std::mutex queue_mutex_;
    std::deque<Json> network_messages_;
    std::deque<std::string> transport_errors_;

    cocos2d::Node* static_map_{nullptr};
    cocos2d::Node* dynamic_map_{nullptr};
    struct Ticket {
        cocos2d::Node* root{};
        cocos2d::Label* name{};
        cocos2d::Label* time{};
        cocos2d::Label* brief{};
        cocos2d::Label* points{};
        cocos2d::DrawNode* progress{};
    };
    struct Avatar {
        Chef3D* chef{};
        cocos2d::DrawNode* shadow{};
        cocos2d::Label* tag{};
    };
    std::array<Ticket, 4> tickets_{};
    std::array<Avatar, 2> avatars_{};
    std::set<cocos2d::EventKeyboard::KeyCode> keys_;
    cocos2d::Label* hint_{};
    float notification_time_{};
    cocos2d::Node* modal_{nullptr};
    cocos2d::Label* modal_detail_{nullptr};
    cocos2d::Label* score_label_{nullptr};
    cocos2d::Label* time_label_{nullptr};
    cocos2d::Label* role_label_{nullptr};
    cocos2d::Label* bonus_label_{nullptr};
    cocos2d::Label* held_label_{nullptr};
    cocos2d::Label* network_label_{nullptr};
    cocos2d::Label* event_label_{nullptr};
    Button* lobby_ready_{nullptr};
    Button* lobby_start_{nullptr};
    Button* action_button_{nullptr};
    Button* pause_button_{nullptr};
    Button* reconnect_button_{nullptr};
    cocos2d::DrawNode* joystick_base_{nullptr};
    cocos2d::DrawNode* joystick_stick_{nullptr};
    cocos2d::Vec2 joystick_direction_{cocos2d::Vec2::ZERO};
    int joystick_touch_id_{-1};
    cocos2d::Vec2 last_sent_direction_{999, 999};
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    cocos2d::Vec2 world_origin_{32, 82};
    float world_scale_{0.86F};
#else
    cocos2d::Vec2 world_origin_{200, 143};
    float world_scale_{0.72F};
#endif
};

}  // namespace kitchen::ui
