#pragma once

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
    void ShowJoinDialog();
    void ShowHelp();
    void Start(LevelId level, bool coop);
    void CloseDialog();
    Chef3D* hero_{};
    cocos2d::Node* dialog_{};
};

}  // namespace kitchen::ui
