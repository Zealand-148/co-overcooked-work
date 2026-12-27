#pragma once

#include <array>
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
    void ShowJoinDialog();
    void Start(bool coop);

    LevelId selected_{LevelId::SunnyKitchen};
    cocos2d::Node* scenery_{nullptr};
    cocos2d::Label* note_{nullptr};
    std::array<Button*, 2> cards_{};
    std::array<cocos2d::Label*, 2> markers_{};
};

}  // namespace kitchen::ui
