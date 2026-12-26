#include "Chef3D.h"

#include <cmath>

#include "ui/TongjiTheme.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

// Unit sphere with outward winding. Each part has its own transform and material.
Mesh* Sphere() {
    constexpr int slices = 20, rings = 12;
    std::vector<float> vertices;
    Mesh::IndexArray indices;
    for (int i = 0; i <= rings; ++i) {
        const float lat = (static_cast<float>(i) / rings - .5F) * 3.14159265F;
        for (int j = 0; j <= slices; ++j) {
            const float lon = j * 6.2831853F / slices;
            vertices.insert(vertices.end(), {std::cos(lat) * std::cos(lon), std::sin(lat),
                                             std::cos(lat) * std::sin(lon)});
            if (!i || !j) continue;
            const int k = i * (slices + 1) + j;
            for (int index : {k - slices - 2, k - 1, k, k - slices - 2, k, k - slices - 1})
                indices.push_back(static_cast<unsigned short>(index));
        }
    }
    return Mesh::create(vertices, vertices, {}, indices);
}

Sprite3D* Part(Node* parent, Vec3 position, Vec3 radius, Color3B color) {
    auto* part = Sprite3D::create();
    part->addMesh(Sphere());
    part->genMaterial(true);
    part->setColor(color);
    part->setPosition3D(position);
    part->setScaleX(radius.x);
    part->setScaleY(radius.y);
    part->setScaleZ(radius.z);
    parent->addChild(part);
    return part;
}

}  // namespace

void InstallChefCamera(Scene* scene) {
    auto* camera = Camera::createOrthographic(1280, 720, -1024, 1024);
    camera->setCameraFlag(CameraFlag::USER1);
    camera->setDepth(1);
    scene->addChild(camera);
    scene->addChild(AmbientLight::create(Color3B(155, 147, 148)));
    scene->addChild(DirectionLight::create({.5F, -.8F, -.65F}, Color3B(159, 157, 145)));
}

Chef3D* Chef3D::Create(int player) {
    auto* chef = new (std::nothrow) Chef3D();
    if (!chef || !chef->init()) {
        delete chef;
        return nullptr;
    }
    chef->autorelease();
    chef->Build(player);
    chef->setCameraMask(static_cast<unsigned short>(CameraFlag::USER1), true);
    return chef;
}

void Chef3D::Build(int player) {
    const Color3B fur(216, 89, 38), ink(53, 33, 37), cream(255, 236, 192);
    // Tongji theme: blue apron for seat 0, sakura-pink apron for seat 1.
    const Color3B apron = player == 0 ? kBlue : kSakuraDeep;
    const Color3B gold(255, 188, 46);
    body_ = Node::create();
    addChild(body_);
    Part(body_, {0, -7, 0}, {12, 12, 9}, Color3B::WHITE);
    Part(body_, {0, -10, 3}, {11, 10, 8}, apron);
    Part(body_, {0, -11, 11}, {3, 3, 1}, gold);
    Part(body_, {0, 8, 0}, {17, 14, 13}, fur);
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1.F : -1.F;
        feet_[i] = Part(body_, {s * 6, -19, 2}, {5, 4, 6}, ink);
        arms_[i] = Part(body_, {s * 12, -8, 4}, {4, 6, 4}, ink);
        Part(body_, {s * 13, 18, -2}, {6, 7, 4}, cream);
        Part(body_, {s * 13, 18, 1}, {4, 5, 2}, ink);
        Part(body_, {s * 9, 5, 7}, {8, 6, 5}, cream);
        Part(body_, {s * 7, 8, 11}, {4, 5, 2}, Color3B(116, 49, 30));
        Part(body_, {s * 7, 9, 13}, {2.4F, 3.2F, 1.5F}, ink);
        Part(body_, {s * 7 - .6F, 10, 14.4F}, {.8F, .9F, .5F}, Color3B::WHITE);
        Part(body_, {s * 7, 15, 10}, {3, 1.6F, 1}, cream);
        Part(body_, {s * 4, -3, 9}, {5, 2.4F, 2}, apron);
    }
    Part(body_, {0, 4, 12}, {6, 4, 3}, cream);
    Part(body_, {0, 6, 15}, {2.8F, 1.8F, 1.2F}, ink);
    // Sakura badge on the chest and a small pink pin on the chef hat.
    Part(body_, {4, -5, 11.4F}, {2.6F, 2.6F, 1.2F}, kSakura);
    Part(body_, {4, -5, 12.4F}, {1.0F, 1.0F, .8F}, gold);
    Part(body_, {-8, 25, 8}, {2.4F, 2.4F, 1.4F}, kSakura);
    Part(body_, {-8, 25, 9.2F}, {.9F, .9F, .7F}, kGold);
    Part(body_, {0, 21, 2}, {11, 5, 10}, Color3B::WHITE);
    for (float x : {-8.F, 8.F, 0.F})
        Part(body_, {x, x == 0 ? 30.F : 27.F, 1}, {8, 7, 9}, Color3B::WHITE);
}

void Chef3D::Pose(float dt, const cocos2d::Vec2& direction, bool carrying) {
    const bool moving = direction.lengthSquared() > .01F;
    clock_ += dt * (moving ? 14.F : 3.F);
    const float step = moving ? std::sin(clock_) : 0;
    const float target = moving ? std::atan2(direction.x, -direction.y) * 57.29578F : 0;
    yaw_ += std::remainder(target - yaw_, 360.F) * std::min(1.F, dt * 15);
    body_->setRotation3D({8, yaw_, 0});
    body_->setPositionY(moving ? 2 * std::abs(step) : .55F * std::sin(clock_));
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1.F : -1.F;
        feet_[i]->setPositionZ(2 + s * step * 5);
        arms_[i]->setPosition3D(carrying ? Vec3(s * 8, -6, 12) : Vec3(s * 12, -8, 4 - s * step * 5));
    }
}

}  // namespace kitchen::ui
