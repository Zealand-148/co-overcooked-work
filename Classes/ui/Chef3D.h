#pragma once

#include "cocos2d.h"

namespace kitchen::ui {

// A dedicated orthographic pass keeps the character on the same pixel grid as the floor.
void InstallChefCamera(cocos2d::Scene* scene);

class Chef3D : public cocos2d::Node {
public:
    static Chef3D* Create(int player);
    void Pose(float dt, const cocos2d::Vec2& direction, bool carrying);
private:
    void Build(int player);
    cocos2d::Node* body_{};
    cocos2d::Node* feet_[2]{};
    cocos2d::Node* arms_[2]{};
    float clock_{};
    float yaw_{};
};

}  // namespace kitchen::ui
