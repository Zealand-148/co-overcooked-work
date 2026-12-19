#include "KitchenArt.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

const Color4F ink(.16F, .22F, .22F, 1), cream(1, .96F, .81F, 1);
const Color4F maple(.85F, .53F, .27F, 1), mint(.19F, .62F, .48F, 1);
const Color4F red(.93F, .24F, .13F, 1), gold(1, .72F, .19F, 1);

void Counter(DrawNode* d, Vec2 p, Vec2 half, Color4F top) {
    d->drawSolidRect(p - half - Vec2(2, 5), p + half + Vec2(2, 2), ink);
    d->drawSolidRect(p - half - Vec2(0, 3), p + half, maple);
    d->drawSolidRect(p - half + Vec2(0, 5), p + half, top);
    d->drawSolidRect(p + Vec2(-half.x, half.y - 2), p + half, Color4F(1, 1, 1, .55F));
}

void Icon(DrawNode* d, StationType type, Vec2 p) {
    const auto dot = [=](float x, float y, float r, Color4F color) {
        d->drawSolidCircle(p + Vec2(x, y), r, 0, 24, color);
    };
    const auto line = [=](float x, float y, float u, float v, float r, Color4F color) {
        d->drawSegment(p + Vec2(x, y), p + Vec2(u, v), r, color);
    };
    switch (type) {
        case StationType::TomatoSource:
        case StationType::OnionSource:
            for (float x : {-9.F, 9.F, 0.F}) {
                const float y = x == 0 ? -6.F : 6.F;
                dot(x, y, 10, ink);
                dot(x, y, 9, type == StationType::TomatoSource ? red : Color4F(.72F, .45F, .79F, 1));
                dot(x - 3, y + 3, 2, cream);
                line(x - 3, y + 9, x + 3, y + 7, 2, mint);
                line(x, y + 7, x + 2, y + 12, 1.5F, mint);
            }
            break;
        case StationType::ChickenSource:
            line(-11, -10, 3, 2, 5, ink);
            line(-11, -10, 3, 2, 3, cream);
            dot(-14, -8, 4, cream);
            dot(-10, -13, 4, cream);
            dot(6, 6, 13, ink);
            dot(6, 6, 11, Color4F(.98F, .51F, .28F, 1));
            line(1, 10, 6, 12, 2, cream);
            break;
        case StationType::CuttingBoard:
            line(-12, -11, 12, -11, 2, maple);
            line(-14, 0, 7, 9, 6, ink);
            line(-14, 0, 6, 9, 4, Color4F::WHITE);
            line(7, 11, 17, 15, 3, ink);
            for (float x : {3.F, 10.F, 17.F}) line(x, -6, x - 2, 0, 2, mint);
            break;
        case StationType::Stove:
            dot(-3, 0, 19, red);
            dot(-3, 0, 16, ink);
            line(8, 4, 21, 10, 3, ink);
            dot(-3, 0, 12, Color4F(.33F, .38F, .42F, 1));
            dot(-4, 2, 8, cream);
            dot(-3, 1, 4, gold);
            break;
        case StationType::Trash:
            line(-5, 1, 5, 1, 12, ink);
            line(-6, -6, -6, 4, 2, mint);
            line(6, -6, 6, 4, 2, mint);
            line(-16, 13, 16, 13, 2, mint);
            line(-4, 17, 4, 17, 2, ink);
            break;
        case StationType::Serving:
            dot(0, 0, 15, gold);
            dot(0, 16, 3, ink);
            line(-18, -3, 18, -3, 3, ink);
            line(-15, -10, 15, -10, 4, cream);
            line(-8, 5, -5, 9, 2, cream);
            break;
        case StationType::PlateSource:
        case StationType::Assembly:
            dot(0, -2, 18, ink);
            dot(0, 1, 17, Color4F::WHITE);
            dot(0, 1, 13, Color4F(.63F, .84F, .85F, 1));
            dot(0, 1, 11, cream);
            if (type == StationType::Assembly) {
                line(0, -6, 0, 8, 2, mint);
                line(-7, 1, 7, 1, 2, mint);
            }
            break;
    }
}

}  // namespace

void DrawKitchen(Node* parent, const KitchenLevel& level, Vec2 origin, float scale) {
    auto* floor = DrawNode::create();
    parent->addChild(floor);
    const bool sunny = level.id == LevelId::SunnyKitchen;
    const Vec2 size(level.world_size.x * scale, level.world_size.y * scale);
    Counter(floor, origin + size / 2, size / 2 + Vec2(9, 9), maple);
    const float w = size.x / 20, h = size.y / 10;
    for (int i = 0; i < 20; ++i) {
        for (int j = 0; j < 10; ++j) {
            const Vec2 a = origin + Vec2(i * w, j * h);
            const bool light = (i + j) % 2 == 0;
            const Color3B tile = sunny ? (light ? Color3B(255, 233, 193) : Color3B(245, 215, 167))
                                      : (light ? Color3B(196, 229, 219) : Color3B(173, 213, 205));
            floor->drawSolidRect(a, a + Vec2(w, h), Color4F(tile));
            floor->drawSegment(a + Vec2(3, h - 2), a + Vec2(w - 3, h - 2), 1, Color4F(1, 1, 1, .32F));
        }
    }
    for (const auto& wall : level.walls) {
        const Vec2 p = origin + Vec2(wall.center.x, wall.center.y) * scale;
        const Vec2 half = Vec2(wall.half_size.x, wall.half_size.y) * scale;
        Counter(floor, p, half, Color4F(.67F, .37F, .21F, 1));
        for (int i = -1; i <= 1; ++i) {
            const Vec2 q = p + (sunny ? Vec2(58.F * i, 3) : Vec2(0, 46.F * i));
            floor->drawSolidCircle(q, 17, 0, 24, ink);
            floor->drawSolidCircle(q, 14, 0, 24, cream);
            for (float x : {-8.F, 8.F, 0.F})
                floor->drawSegment(q, q + Vec2(x, x == 0 ? 11.F : 1.F), 5, mint);
        }
    }
    for (const Station& station : level.stations) {
        const Vec2 p = origin + Vec2(station.center.x, station.center.y) * scale;
        Counter(floor, p, Vec2(station.half_size.x, station.half_size.y) * scale,
                station.type == StationType::Serving ? mint : cream);
        Icon(floor, station.type, p + Vec2(0, 2));
        const float y = p.y + (station.center.y < 100 ? -40.F : 40.F);
        Panel(parent, p.x - 33, y - 11, 66, 22, ink);
        Text(parent, StationName(station.type), p.x, y, 16, Color3B::WHITE);
    }
}

}  // namespace kitchen::ui
