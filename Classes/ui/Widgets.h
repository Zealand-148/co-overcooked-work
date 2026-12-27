#ifndef STOVE_SQUAD_CLASSES_UI_WIDGETS_H_
#define STOVE_SQUAD_CLASSES_UI_WIDGETS_H_

#include <cstddef>
#include <functional>
#include <string>

#include "cocos2d.h"
#include "net/Protocol.h"

namespace kitchen::ui {

// UI 使用引擎坐标，规则层的 kitchen::Vec2 不依赖 Cocos。
using Vec2 = cocos2d::Vec2;
using Color = cocos2d::Color3B;
namespace theme {
inline const Color kInk{16, 52, 81};
inline const Color kBlue{0, 87, 153};
inline const Color kLake{17, 121, 120};
inline const Color kPaper{255, 250, 237};
inline const Color kMist{219, 237, 249};
inline const Color kSlate{65, 93, 116};
inline const Color kOrange{213, 77, 24};
inline const Color kGold{255, 202, 86};
inline const Color kRed{189, 50, 50};
}  // namespace theme

// 枚举仅用于图集索引，不参与存盘和网络协议。
enum class Art {
  Chop,
  Oil,
  Alumni,
  Nanchang,
  MilkTea,
  Bread,
  TeaSet,
  ChopBun,
  TomatoEgg,
  SeaweedWing,
  GlazedRibs,
  SoyEgg,
  RicePortion,
  Blanched,
  BeatenEgg,
  Pork,
  Greens,
  Dough,
  Tomato,
  Egg,
  Wing,
  Ribs,
  Mince,
  Rice,
  Tea,
  Board,
  Mixer,
  Stove,
  Soup,
  Wok,
  Cooker,
  Fryer,
  Glaze,
  Steamer,
  Seasoning,
  Oven,
  Brewer,
  Register,
  Plates,
  Bin,
  Bell,
  Blossom,
  Ginkgo
};

Art RecipeIcon(RecipeId id);
Art StationIcon(StationType type);
Art ItemIcon(const Item& item);
cocos2d::Sprite* Icon(cocos2d::Node* parent, Art art, float x, float y,
                      float size, int z = 3);
void SmoothIcon(cocos2d::Sprite* sprite);
void Poster(cocos2d::Node* parent, LevelId level);
cocos2d::Label* Text(
    cocos2d::Node* parent, const std::string& text, float x, float y,
    float size = 24, Color color = theme::kInk,
    cocos2d::TextHAlignment alignment = cocos2d::TextHAlignment::CENTER);
void FitText(cocos2d::Label* label, float width);
cocos2d::DrawNode* Panel(cocos2d::Node* parent, float x, float y, float width,
                         float height, Color fill, float radius = 12,
                         int z = 0);
void RoundRect(cocos2d::DrawNode* pen, float x, float y, float w, float h,
               float radius, cocos2d::Color4F fill);
void Ticket(cocos2d::Node* parent, float x, float y, float w, float h);

// 场景通过回调注入行为。按钮只负责命中、按压和取消，不需要知道任何游戏规则。
class Button : public cocos2d::LayerColor {
 public:
  static Button* Create(const std::string& text, const Vec2& position,
                        const cocos2d::Size& size,
                        std::function<void()> callback,
                        Color color = theme::kBlue);
  void SetText(const std::string& text);
  void SetFill(Color color);
  void CancelPress();

 private:
  bool Init(const std::string& text, const Vec2& position,
            const cocos2d::Size& size, std::function<void()> callback,
            Color color);
  bool Hit(cocos2d::Touch* touch) const;
  cocos2d::Label* label_{nullptr};
  cocos2d::DrawNode* face_{nullptr};
  std::function<void()> callback_;
  int finger_{-1};
  Color fill_{};
};

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
// Windows 全屏时避免原生 EDIT 子窗口抢走 GLFW 主窗口焦点。
class HostAddressField final : public cocos2d::Node {
 public:
  CREATE_FUNC(HostAddressField);
  bool init() override;
  void setText(const std::string& value);
  const std::string& getText() const { return value_; }

 private:
  using Key = cocos2d::EventKeyboard::KeyCode;
  void OnKey(Key key);
  void Refresh();
  std::string value_;
  std::size_t cursor_{};
  float advance_{};
  bool focused_{};
  bool selected_{};
  bool ctrl_{};
  cocos2d::Label* text_{};
  cocos2d::Label* hint_{};
  cocos2d::DrawNode* border_{};
  cocos2d::DrawNode* selection_{};
  cocos2d::DrawNode* caret_{};
};
#endif

void AddMusicSwitch(cocos2d::Node* parent, const Vec2& position,
                    const cocos2d::Size& size);
void AddModalShield(cocos2d::Node* parent);
std::string DescribeItem(const Item* item);
bool IsValidIpv4(const std::string& host);
void ShowLocalIpv4(std::function<void(const std::string&)> callback);
// Windows 房主用管理员权限放行 TCP 47077，解决系统防火墙拦截局域网入站。
// 其他平台没有需要放行的桌面防火墙，返回 false 即可。
bool AllowLanFirewall();

}  // namespace kitchen::ui

#endif  // STOVE_SQUAD_CLASSES_UI_WIDGETS_H_
