#pragma once

#include <array>

#include "cocos2d.h"
#include "ui/Widgets.h"

namespace kitchen::ui {

class Chef3D;

class MainScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* Create();
    bool init() override;

private:
    void BuildMenu();
    void BuildCards();
    void RefreshTabs();
    void ShowJoinDialog();
    void ShowHelp();
    void ShowVersionDialog();
    void Start(LevelId level, bool coop);
    void CloseDialog();
    Chef3D* hero_{};
    cocos2d::Node* dialog_{};
    cocos2d::Node* cards_node_{};
    std::array<Button*, 4> tabs_{};
    Button* anniversary_button_{};
    int version_filter_{0};
    bool anniversary_{false};
};

}  // namespace kitchen::ui
