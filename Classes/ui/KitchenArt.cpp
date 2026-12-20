#include "KitchenArt.h"

#include <algorithm>
#include <cmath>

#include "ui/TongjiTheme.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

const Color4F ink(.16F, .22F, .22F, 1), cream(1, .96F, .81F, 1);
const Color4F maple(.85F, .53F, .27F, 1), mint(.19F, .62F, .48F, 1);
const Color4F red(.93F, .24F, .13F, 1), gold(1, .72F, .19F, 1);
const Color4F white(1, 1, 1, 1);

void Counter(DrawNode* d, Vec2 p, Vec2 half, Color4F top, Color4F base = maple) {
    d->drawSolidRect(p - half - Vec2(2, 5), p + half + Vec2(2, 2), ink);
    d->drawSolidRect(p - half - Vec2(0, 3), p + half, base);
    d->drawSolidRect(p - half + Vec2(0, 5), p + half, top);
    d->drawSolidRect(p + Vec2(-half.x, half.y - 2), p + half, Color4F(1, 1, 1, .55F));
}

void Petal(DrawNode* d, Vec2 q, float size, float alpha) {
    const Color4F petal = Rgba(kSakura, alpha);
    d->drawSolidCircle(q, size * .55F, 0, 12, petal);
    d->drawTriangle(q + Vec2(-size * .6F, -size * .15F), q + Vec2(size * .6F, -size * .15F),
                    q + Vec2(0, size * .85F), petal);
}

void SakuraFlower(DrawNode* d, Vec2 q, float size, float alpha) {
    for (int i = 0; i < 5; ++i) {
        const float angle = i * 1.256637F + .3F;
        const Vec2 center = q + Vec2(std::cos(angle), std::sin(angle)) * size * .72F;
        d->drawSolidCircle(center, size * .55F, 0, 16, Rgba(kSakura, alpha));
    }
    d->drawSolidCircle(q, size * .32F, 0, 12, Rgba(kGold, alpha));
}

void Icon(DrawNode* d, StationType type, Vec2 p) {
    const auto dot = [=](float x, float y, float r, Color4F color) {
        d->drawSolidCircle(p + Vec2(x, y), r, 0, 24, color);
    };
    const auto line = [=](float x, float y, float u, float v, float r, Color4F color) {
        d->drawSegment(p + Vec2(x, y), p + Vec2(u, v), r, color);
    };
    const auto box = [=](float x, float y, float w, float h, Color4F color) {
        d->drawSolidRect(p + Vec2(x, y), p + Vec2(x + w, y + h), color);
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
        case StationType::PorkChopSource:
            dot(0, 0, 15, ink);
            dot(0, 0, 13, Color4F(.92F, .45F, .44F, 1));
            dot(-4, 4, 4, Color4F(1, .78F, .76F, 1));
            line(-9, -4, 8, -4, 2, cream);
            line(-9, 2, 6, 2, 1.5F, Color4F(1, .82F, .80F, 1));
            dot(14, 8, 4, ink);
            dot(14, 8, 3, cream);
            dot(18, 11, 3, ink);
            dot(18, 11, 2.2F, cream);
            break;
        case StationType::PorkBellySource:
            box(-14, -10, 28, 21, ink);
            box(-13, -9, 26, 6, Color4F(.96F, .62F, .58F, 1));
            box(-13, -2, 26, 3, cream);
            box(-13, 2, 26, 5, Color4F(.87F, .42F, .40F, 1));
            box(-13, 8, 26, 3, Color4F(1, .82F, .78F, 1));
            line(-10, 6, 10, 6, 1.5F, Color4F(1, .78F, .74F, 1));
            break;
        case StationType::RiceSource:
            dot(0, -6, 14, ink);
            dot(0, -5, 13, Color4F(.95F, .93F, .88F, 1));
            line(-13, 1, 13, 1, 2, Color4F(.62F, .78F, .92F, 1));
            dot(-6, 5, 4, white);
            dot(0, 8, 5, white);
            dot(6, 5, 4, white);
            dot(-2, 4, 3, Color4F(.99F, .98F, .95F, 1));
            break;
        case StationType::FlourSource:
        case StationType::GlutinousFlourSource:
        case StationType::RiceFlourSource: {
            const Color4F accent = type == StationType::FlourSource
                                       ? Rgba(kBlue)
                                       : type == StationType::GlutinousFlourSource
                                             ? Rgba(kSakuraDeep)
                                             : Rgba(kTeal);
            box(-12, -13, 24, 26, ink);
            box(-11, -12, 22, 23, cream);
            line(-7, 12, 7, 12, 3, Color4F(.72F, .55F, .38F, 1));
            dot(0, 16, 5, Color4F(.98F, .94F, .84F, 1));
            dot(0, -2, 6, accent);
            dot(0, -2, 2.4F, cream);
            break;
        }
        case StationType::MeatFillingSource:
            dot(0, -3, 14, ink);
            dot(0, -2, 13, Color4F(.75F, .86F, .95F, 1));
            dot(-5, 1, 4, Color4F(.92F, .50F, .48F, 1));
            dot(2, 4, 4, Color4F(.96F, .58F, .54F, 1));
            dot(6, -1, 4, Color4F(.88F, .44F, .44F, 1));
            dot(-1, -2, 4, Color4F(.96F, .58F, .54F, 1));
            break;
        case StationType::NoodleSource:
            for (float x : {-9.F, -3.F, 3.F, 9.F}) {
                line(x, -13, x, 12, 4, ink);
                line(x, -13, x, 12, 2.4F, Color4F(.98F, .82F, .42F, 1));
            }
            line(-13, 0, 13, 0, 4, ink);
            line(-13, 0, 13, 0, 2.4F, Color4F(.78F, .45F, .25F, 1));
            break;
        case StationType::ScallionSource:
            for (float x : {-8.F, -2.6F, 2.8F, 8.4F}) {
                line(x + 2, -12, x - 2, 13, 5, ink);
                line(x + 2, -12, x - 2, 13, 3, Color4F(.36F, .68F, .38F, 1));
                dot(x + 2, -11, 3, cream);
            }
            line(-4, -2, 10, -4, 3, Color4F(.72F, .55F, .34F, 1));
            break;
        case StationType::SoybeanSource:
        case StationType::RedBeanSource: {
            const Color4F bean = type == StationType::SoybeanSource ? Color4F(.95F, .79F, .34F, 1)
                                                                   : Color4F(.72F, .24F, .28F, 1);
            const Color4F shine = type == StationType::SoybeanSource ? Color4F(1, .93F, .66F, 1)
                                                                    : Color4F(.95F, .62F, .58F, 1);
            for (Vec2 q : {Vec2(-8, 5), Vec2(0, 8), Vec2(8, 5), Vec2(-5, -4), Vec2(4, -4)}) {
                d->drawSolidCircle(p + q, 6.5F, 0, 20, ink);
                d->drawSolidCircle(p + q, 5.4F, 0, 20, bean);
                d->drawSolidCircle(p + q + Vec2(-1.6F, 1.8F), 1.6F, 0, 12, shine);
            }
            break;
        }
        case StationType::SakuraSource:
            SakuraFlower(d, p, 13, 1.F);
            break;
        case StationType::CuttingBoard:
            line(-12, -11, 12, -11, 2, maple);
            line(-14, 0, 7, 9, 6, ink);
            line(-14, 0, 6, 9, 4, white);
            line(7, 11, 17, 15, 3, ink);
            for (float x : {3.F, 10.F, 17.F}) line(x, -6, x - 2, 0, 2, mint);
            break;
        case StationType::Marinate:
            dot(0, -2, 16, ink);
            dot(0, -1, 15, Color4F(.68F, .84F, .96F, 1));
            line(-14, 0, 14, 0, 1.5F, Color4F(.88F, .95F, 1, 1));
            dot(-3, 2, 8, ink);
            dot(-3, 2, 7, Color4F(.93F, .48F, .46F, 1));
            dot(6, 5, 3, cream);
            dot(-10, 7, 2, white);
            dot(9, -6, 2, white);
            break;
        case StationType::Stove:
            dot(-3, 0, 19, red);
            dot(-3, 0, 16, ink);
            line(8, 4, 21, 10, 3, ink);
            dot(-3, 0, 12, Color4F(.33F, .38F, .42F, 1));
            dot(-4, 2, 8, cream);
            dot(-3, 1, 4, gold);
            break;
        case StationType::Fryer:
            box(-17, -11, 34, 17, ink);
            box(-16, -10, 32, 15, Color4F(.34F, .39F, .44F, 1));
            box(-14, -8, 28, 8, Color4F(.98F, .78F, .30F, 1));
            dot(-8, -3, 3, Color4F(1, .90F, .55F, 1));
            dot(-1, -1, 3, Color4F(1, .90F, .55F, 1));
            dot(6, -3, 3, Color4F(1, .90F, .55F, 1));
            dot(-10, -6, 1.6F, white);
            dot(3, -6, 1.6F, white);
            line(13, 8, 23, 15, 4, ink);
            line(13, 8, 22, 14, 2, Color4F(.55F, .60F, .66F, 1));
            break;
        case StationType::Braiser:
            box(-18, -13, 36, 21, ink);
            box(-17, -12, 34, 19, Color4F(.30F, .35F, .42F, 1));
            line(-21, -3, -17, -3, 3, ink);
            line(17, -3, 21, -3, 3, ink);
            box(-15, 6, 30, 4, ink);
            box(-14, 7, 28, 2, Color4F(.44F, .49F, .56F, 1));
            dot(0, 13, 4, ink);
            line(-6, 15, -8, 22, 2, cream);
            line(6, 15, 8, 22, 2, cream);
            break;
        case StationType::Steamer:
            box(-17, -13, 34, 12, ink);
            box(-16, -12, 32, 10, Color4F(.90F, .76F, .54F, 1));
            box(-17, 0, 34, 12, ink);
            box(-16, 1, 32, 10, Color4F(.96F, .83F, .61F, 1));
            line(-14, -7, 14, -7, 1.5F, Color4F(.72F, .56F, .36F, 1));
            line(-14, 6, 14, 6, 1.5F, Color4F(.72F, .56F, .36F, 1));
            box(-15, 12, 30, 5, ink);
            box(-14, 13, 28, 3, Color4F(.96F, .83F, .61F, 1));
            dot(-6, 21, 2, Color4F(1, 1, 1, .85F));
            dot(6, 21, 2, Color4F(1, 1, 1, .85F));
            break;
        case StationType::NoodlePot:
            box(-17, -11, 34, 17, ink);
            box(-16, -10, 32, 15, Color4F(.32F, .37F, .43F, 1));
            box(-14, -8, 28, 8, Color4F(.96F, .84F, .56F, 1));
            line(-9, -4, 8, -4, 2, Color4F(1, .95F, .78F, 1));
            line(-5, 0, 11, 0, 2, Color4F(1, .95F, .78F, 1));
            line(-21, -3, -17, -3, 3, ink);
            line(17, -3, 21, -3, 3, ink);
            line(2, 5, 18, 18, 2.4F, Color4F(.72F, .5F, .3F, 1));
            break;
        case StationType::SoyMilkMachine:
            box(-14, -15, 28, 29, ink);
            box(-13, -14, 26, 27, Color4F(.90F, .94F, .97F, 1));
            box(-9, -7, 18, 13, Color4F(.62F, .84F, .92F, 1));
            box(-8, -6, 16, 6, white);
            dot(8, 8, 2.6F, Rgba(kSakura));
            box(-15, -17, 30, 3, ink);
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
            dot(0, 1, 17, white);
            dot(0, 1, 13, Color4F(.63F, .84F, .85F, 1));
            dot(0, 1, 11, cream);
            if (type == StationType::Assembly) {
                line(0, -6, 0, 8, 2, mint);
                line(-7, 1, 7, 1, 2, mint);
            }
            break;
        default:
            box(-12, -12, 24, 24, ink);
            box(-11, -11, 22, 22, cream);
            break;
    }
}

struct FloorTheme {
    Color3B tile_light;
    Color3B tile_dark;
    Color4F frame;
    Color4F wall_base;
    Color4F wall_top;
    Color4F accent;
    bool sakura{false};
    bool night{false};
    bool anniversary{false};
};

FloorTheme ThemeFor(const KitchenLevel& level) {
    FloorTheme t;
    switch (level.id) {
        case LevelId::SunnyKitchen:
            t = {{255, 240, 214}, {244, 220, 180}, Color4F(.72F, .45F, .26F, 1),
                 Color4F(.66F, .38F, .22F, 1), Color4F(.67F, .37F, .21F, 1), Color4F(.19F, .62F, .48F, 1)};
            break;
        case LevelId::IslandKitchen:
            t = {{212, 236, 226}, {190, 222, 210}, Color4F(.30F, .48F, .42F, 1),
                 Color4F(.24F, .42F, .36F, 1), Color4F(.26F, .44F, .38F, 1), Color4F(.16F, .55F, .42F, 1)};
            break;
        case LevelId::NightMarket:
            t = {{40, 52, 84}, {30, 40, 68}, Color4F(.09F, .14F, .27F, 1),
                 Color4F(.07F, .11F, .22F, 1), Color4F(.10F, .16F, .30F, 1), Color4F(1, .72F, .19F, 1)};
            t.night = true;
            break;
        case LevelId::JiadingCanteen:
            t = {{224, 238, 250}, {202, 222, 240}, Color4F(.24F, .40F, .58F, 1),
                 Color4F(.18F, .34F, .52F, 1), Color4F(.20F, .36F, .54F, 1), Color4F(.35F, .58F, .78F, 1)};
            break;
        case LevelId::SakuraCanteen:
            t = {{255, 241, 246}, {251, 224, 234}, Color4F(.80F, .55F, .64F, 1),
                 Color4F(.72F, .46F, .56F, 1), Color4F(.80F, .56F, .66F, 1), Color4F(.90F, .58F, .68F, 1)};
            t.sakura = true;
            break;
    }
    if (level.spring_season) t.sakura = true;
    t.anniversary = level.anniversary;
    return t;
}

}  // namespace

void DrawKitchen(Node* parent, const KitchenLevel& level, Vec2 origin, float scale) {
    auto* floor = DrawNode::create();
    parent->addChild(floor);
    const FloorTheme theme = ThemeFor(level);
    const Vec2 size(level.world_size.x * scale, level.world_size.y * scale);
    Counter(floor, origin + size / 2, size / 2 + Vec2(9, 9), theme.frame, theme.wall_base);
    const float w = size.x / 20, h = size.y / 10;
    for (int i = 0; i < 20; ++i) {
        for (int j = 0; j < 10; ++j) {
            const Vec2 a = origin + Vec2(i * w, j * h);
            const bool light = (i + j) % 2 == 0;
            floor->drawSolidRect(a, a + Vec2(w, h), Color4F(light ? theme.tile_light : theme.tile_dark));
            floor->drawSegment(a + Vec2(3, h - 2), a + Vec2(w - 3, h - 2), 1,
                               Color4F(1, 1, 1, theme.night ? .10F : .32F));
        }
    }
    if (theme.sakura) {
        // Deterministic petal drifts along the floor edges so the play field stays readable.
        for (int i = 0; i < 46; ++i) {
            const float fx = std::fmod(i * 97.31F + 13.F, 100.F) / 100.F;
            const float fy = std::fmod(i * 57.17F + 7.F, 100.F) / 100.F;
            float x = fx, y = fy;
            if (i % 3 == 0) y = fy * .10F;
            else if (i % 3 == 1) y = .90F + fy * .10F;
            else x = i % 2 == 0 ? fx * .07F : .93F + fx * .07F;
            Petal(floor, origin + Vec2(x * size.x, y * size.y), 4.5F + (i % 3) * 1.2F, .80F);
        }
        for (Vec2 q : {Vec2(.035F, .055F), Vec2(.965F, .945F), Vec2(.955F, .065F), Vec2(.045F, .935F)})
            SakuraFlower(floor, origin + Vec2(q.x * size.x, q.y * size.y), 11, .90F);
    }
    if (theme.night) {
        for (int i = 0; i < 13; ++i) {
            const Vec2 q = origin + Vec2((i + .5F) / 13.F * size.x, size.y - 9);
            floor->drawSegment(q, q + Vec2(0, -7), 1.4F, Color4F(.55F, .42F, .28F, 1));
            floor->drawSolidCircle(q + Vec2(0, -14), 8, 0, 18, Color4F(.86F, .25F, .22F, 1));
            floor->drawSolidRect(q + Vec2(-5, -17), q + Vec2(5, -15), Rgba(kGold));
            floor->drawSolidCircle(q + Vec2(0, -14), 3, 0, 12, Color4F(1, .86F, .48F, 1));
        }
    }
    if (theme.anniversary) {
        const Vec2 tl = origin, br = origin + size;
        const Color4F trim = Rgba(kGold, .95F);
        const float len = 70;
        for (Vec2 corner : {tl, Vec2(br.x, tl.y), br, Vec2(tl.x, br.y)}) {
            const float sx = corner.x == tl.x ? 1.F : -1.F;
            const float sy = corner.y == tl.y ? 1.F : -1.F;
            floor->drawSegment(corner, corner + Vec2(sx * len, 0), 5, trim);
            floor->drawSegment(corner, corner + Vec2(0, sy * len), 5, trim);
            floor->drawSolidCircle(corner + Vec2(sx * 22, sy * 22), 6, 0, 16, trim);
        }
    }
    for (const auto& wall : level.walls) {
        const Vec2 p = origin + Vec2(wall.center.x, wall.center.y) * scale;
        const Vec2 half = Vec2(wall.half_size.x, wall.half_size.y) * scale;
        Counter(floor, p, half, theme.wall_top, theme.wall_base);
        const bool horizontal = wall.half_size.x >= wall.half_size.y;
        for (int i = -1; i <= 1; ++i) {
            const Vec2 q = p + (horizontal ? Vec2(std::min(58.F, wall.half_size.x * .55F) * i, 3)
                                           : Vec2(0, std::min(46.F, wall.half_size.y * .55F) * i));
            if (theme.sakura) {
                SakuraFlower(floor, q, 13, 1.F);
                continue;
            }
            floor->drawSolidCircle(q, 17, 0, 24, ink);
            floor->drawSolidCircle(q, 14, 0, 24, theme.night ? Color4F(.92F, .86F, .74F, 1) : cream);
            for (float x : {-8.F, 8.F, 0.F})
                floor->drawSegment(q, q + Vec2(x, x == 0 ? 11.F : 1.F), 5, theme.accent);
        }
    }
    for (const Station& station : level.stations) {
        const Vec2 p = origin + Vec2(station.center.x, station.center.y) * scale;
        Color4F top = cream;
        if (station.type == StationType::Serving) top = Color4F(1, .84F, .50F, 1);
        else if (IsPrepStation(station.type)) top = Color4F(.84F, .93F, .98F, 1);
        else if (IsHeatedStation(station.type)) top = Color4F(1, .90F, .80F, 1);
        else if (station.type == StationType::Trash) top = Color4F(.80F, .84F, .88F, 1);
        Counter(floor, p, Vec2(station.half_size.x, station.half_size.y) * scale, top, theme.frame);
        Icon(floor, station.type, p + Vec2(0, 2));
        const float y = p.y + (station.center.y < 100 ? -40.F : 40.F);
        Panel(parent, p.x - 35, y - 11, 70, 22, ink);
        Text(parent, StationName(station.type), p.x, y, 15, Color3B::WHITE);
    }
}

}  // namespace kitchen::ui
