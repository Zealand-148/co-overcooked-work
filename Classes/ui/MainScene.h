#pragma once

#include "cocos2d.h"
#include "ui/Widgets.h"

namespace kitchen::ui {

class MainScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* Create();
    bool init() override;

private:
    void BuildMenu();
    void ShowJoinDialog();
    void ShowHelp();
    void Start(LevelId level, bool coop);
    cocos2d::Label* saved_session_label_{nullptr};
};

}  // namespace kitchen::ui
