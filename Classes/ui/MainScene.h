#ifndef STOVE_SQUAD_CLASSES_UI_MAIN_SCENE_H_
#define STOVE_SQUAD_CLASSES_UI_MAIN_SCENE_H_

#include <array>
#include <string>
#include <vector>

#include "ui/Widgets.h"

namespace kitchen::ui {

void ShowRecipeBook(cocos2d::Node* parent);

// 菜单只保存尚未开始的选择。进入游戏时把配置传给新场景，避免全局可变状态。
class MainScene : public cocos2d::Scene {
 public:
  static cocos2d::Scene* Create();
  bool init() override;

 private:
  void BuildMenu();
  void SelectLevel(LevelId level);
  void RefreshCard(int index);
  void ShowMenuDialog();
  void BuildMenuDialog(std::vector<RecipeId> draft);
  std::string MenuSummary() const;
  int SelectedIndex() const {
    return selected_ == LevelId::SunnyKitchen ? 0 : 1;
  }
  void ShowJoinDialog();
  void Start(bool coop);

  LevelId selected_{LevelId::SunnyKitchen};
  std::array<std::vector<RecipeId>, 2> menus_;
  cocos2d::Node* scenery_{nullptr};
  cocos2d::Label* note_{nullptr};
  std::array<Button*, 2> cards_{};
  std::array<cocos2d::Label*, 2> details_{};
  std::array<cocos2d::Label*, 2> tasks_{};
  std::array<cocos2d::Label*, 2> markers_{};
  Button* menu_button_{nullptr};
  cocos2d::Node* menu_dialog_{nullptr};
};

}  // namespace kitchen::ui

#endif  // STOVE_SQUAD_CLASSES_UI_MAIN_SCENE_H_
