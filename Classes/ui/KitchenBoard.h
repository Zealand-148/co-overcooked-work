#ifndef STOVE_SQUAD_CLASSES_UI_KITCHEN_BOARD_H_
#define STOVE_SQUAD_CLASSES_UI_KITCHEN_BOARD_H_

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "ui/Widgets.h"

namespace kitchen::ui {

// KitchenScene 按值拥有这个视图对象。Node 的生命期由 Cocos 父子树管理，
// 下方指针只是索引。每次换图时一起清空，绝不把快照里的地址留到下一帧。
class KitchenBoard {
 public:
  void Attach(cocos2d::Node* parent);
  int StationAt(Vec2 tap, const std::vector<Station>& stations) const;
  void ShowRoute(kitchen::Vec2 start, const std::deque<kitchen::Vec2>& route);
  void Render(const GameSnapshot& state, int player_id, const Station* nearest);

 private:
  struct Counter {
    cocos2d::Node* root{};
    cocos2d::Node* selection{};
    cocos2d::Node* cargo{};
    cocos2d::DrawNode* progress{};
    cocos2d::Node* plaque{};
    cocos2d::Label* status{};
    int contents{-1};
  };
  struct Chef {
    cocos2d::Node* root{};
    cocos2d::Sprite* avatar{};
    float stride{};
    int tile{-1};
    cocos2d::Label* name{};
    cocos2d::Node* hand{};
    int contents{-1};
  };
  struct Slip {
    cocos2d::Node* root{};
    cocos2d::Label* clock{};
    cocos2d::DrawNode* bar{};
    uint64_t id{};
  };

  void Build(const GameSnapshot& state);
  void DrawFloor(const KitchenLevel& level);
  void UpdateCounter(Counter& view, const Station& station, bool selected);
  void UpdateChef(Chef& view, const Player& player, bool local, bool playing);
  void DrawQueue();
  void UpdateOrders(const GameSnapshot& state);
  cocos2d::Node* students_{};
  cocos2d::Label* request_{};
  cocos2d::Node* prompt_{};
  uint64_t queue_number_{};
  std::vector<RecipeId> menu_;
  int capacity_{};

  std::optional<LevelId> level_;
  cocos2d::Node* root_{};
  cocos2d::Node* slips_{};
  cocos2d::DrawNode* path_{};
  int last_revenue_{};
  std::vector<Counter> counters_;
  std::vector<Chef> chefs_;
  std::vector<Slip> cards_;
};

}  // namespace kitchen::ui

#endif  // STOVE_SQUAD_CLASSES_UI_KITCHEN_BOARD_H_
