#include "KitchenBoard.h"

#include <algorithm>
#include <cmath>
#include "core/Recipe.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

// 世界坐标统一映射到设计分辨率。所有静态墙体、工位和移动角色使用同一变换。
constexpr float kScale = 0.82F;
const Vec2 kOrigin(181, 118);
Vec2 Screen(kitchen::Vec2 p) { return kOrigin + Vec2(p.x, p.y) * kScale; }

Node* Group(Node* parent, Vec2 position, int z) {
    auto* node = Node::create();
    node->setPosition(position);
    parent->addChild(node, z);
    return node;
}

Color CounterColor(StationType type) {
    switch (type) {
        case StationType::Staging: return Color(137, 71, 35);
        case StationType::Serving: return theme::Orange;
        case StationType::Assembly: return theme::Lake;
        case StationType::Trash: return theme::Slate;
        case StationType::Stove:
        case StationType::CuttingBoard: return Color(135, 74, 43);
        default: return theme::Blue;
    }
}

// 模型预渲染成 4×4 正交图集。只在切换姿态或台面状态时切换纹理区域。
cocos2d::Rect Tile(int index) {
    return {(index % 4) * 256.f, (index / 4) * 256.f, 256.f, 256.f};
}

void SetTile(Sprite* sprite, int& cached, int index) {
    if (cached == index) return;
    cached = index;
    sprite->setTextureRect(Tile(index));
}

Sprite* Prop(Node* parent, int tile, Vec2 at, float size, int layer) {
    auto* prop = Sprite::create("ingredients.png", Tile(tile));
    SmoothIcon(prop);
    prop->setScale(size / 256);
    prop->setPosition(at);
    parent->addChild(prop, layer);
    return prop;
}

// 生料与成品沿用菜谱插画，切好、熟、焦三排模型按食材编号选列。
int PreparedTile(const Item& item) {
    if (item.kind == ItemKind::Food && item.chopped)
        return static_cast<int>(item.heat)*3 + static_cast<int>(item.ingredient);
    if (item.kind == ItemKind::Plate && item.foods.size() == 1 &&
        item.foods.front().ingredient == Ingredient::Greens) return 12;
    return -1;
}

void UpdateIcon(Node* slot, int& cached, const std::optional<Item>& item, bool held = false) {
    slot->setVisible(item.has_value());
    if (!item) return;
    const Art icon = ItemIcon(*item);
    const int tile = PreparedTile(*item);
    const int key = tile >= 0 ? tile : 16 + static_cast<int>(icon);
    if (cached == key) return;
    cached = key;
    slot->removeAllChildren();
    if (held) {
        auto* ring = DrawNode::create();
        ring->drawSolidCircle(Vec2::ZERO, 17, 0, 28, Color4F(theme::Ink));
        ring->drawSolidCircle(Vec2::ZERO, 15, 0, 28, Color4F(theme::Paper));
        slot->addChild(ring);
    }
    if (tile >= 0) Prop(slot, tile, Vec2::ZERO, held ? 34 : 56, 3);
    else Icon(slot, icon, 0, 0, held ? 27 : 43);
}

}  // namespace

void KitchenBoard::Attach(Node* parent) {
    root_ = Group(parent, Vec2::ZERO, 1);
    slips_ = Group(parent, Vec2::ZERO, 4);
}

// 点按区域覆盖图标和下方文字，目标用稳定编号表示，不能跨帧保存工位的指针。
int KitchenBoard::StationAt(Vec2 tap, const std::vector<Station>& stations) const {
    for (const auto& s : stations) {
        const auto p = Screen(s.center);
        const auto half = s.half_size * kScale;
        if (std::abs(tap.x - p.x) <= half.x && std::abs(tap.y - p.y) <= half.y) return s.id;
    }
    return -1;
}

void KitchenBoard::ShowRoute(kitchen::Vec2 start, const std::deque<kitchen::Vec2>& route) {
    if (!path_) return;
    path_->clear();
    Vec2 from = Screen(start);
    for (const auto& point : route) {
        Vec2 to = Screen(point);
        const Vec2 direction = (to - from).getNormalized();
        for (float d = 0; d < from.distance(to); d += 14.f) {
            path_->drawSolidCircle(from + direction * d, 3, 0, 10, Color4F(theme::Blue));
        }
        from = to;
    }
    if (!route.empty()) {
        path_->drawSolidCircle(from, 9, 0, 20, Color4F(theme::Orange));
        path_->drawSolidCircle(from, 5, 0, 20, Color4F(theme::Paper));
    }
}

void KitchenBoard::DrawFloor(const KitchenLevel& level) {
    const bool spring = level.id == LevelId::SunnyKitchen;
    const float w = level.world_size.x * kScale, h = level.world_size.y * kScale;
    auto* floor = DrawNode::create();
    floor->setPosition(kOrigin);
    root_->addChild(floor);
    const Color wood = spring ? Color(89, 142, 166) : Color(174, 104, 56);
    RoundRect(floor, -10, -13, w + 20, h + 22, 22, Color4F(theme::Ink));
    RoundRect(floor, -7, -8, w + 14, h + 15, 18, Color4F(wood));
    RoundRect(floor, -2, -2, w + 4, h + 4, 12, Color4F(theme::Paper));
    // 瓷砖与花叶只提供空间参照。实际碰撞边界只来自关卡蓝图。
    for (int row = 0; row < 8; ++row) {
        for (int col = 0; col < 16; ++col) {
            const float x = col * w / 16, y = row * h / 8;
            const bool odd = (col + row) % 2 == 0;
            const Color tile = spring ? (odd ? Color(245, 231, 203) : Color(252, 242, 217))
                                      : (odd ? Color(243, 209, 167) : Color(251, 223, 183));
            RoundRect(floor, x + 0.6F, y + 0.6F, w / 16 - 1.2F, h / 8 - 1.2F, 4, Color4F(tile));
            if (col && row) {
                const Vec2 diamond[]{{x - 3, y}, {x, y - 3}, {x + 3, y}, {x, y + 3}};
                floor->drawSolidPoly(diamond, 4, Color4F(0.66F, 0.48F, 0.29F, 0.42F));
            }
        }
    }
    for (int i = 0; i < 10; ++i) {
        const float x = kOrigin.x + (i * 149 + 26) % 891;
        const float y = kOrigin.y + (i * 87 + 34) % 431;
        auto* leaf = Icon(root_, spring ? Art::Blossom : Art::Ginkgo, x, y, 17.f + (i % 3) * 6, 1);
        leaf->setRotation(i * 47.f);
        leaf->setOpacity(104);
    }

    for (const kitchen::Rect& planter : level.walls) {
        const auto p = Screen(planter.center);
        const auto half = planter.half_size * kScale;
        auto* box = Group(root_, p, 2);
        Panel(box, -half.x+2, -half.y, 2*half.x-4, half.y*2, Color(134, 66, 39), 7);
        Panel(box, -half.x+3, -half.y+8, 2*half.x-6, half.y*2-8, Color(235, 143, 75), 6, 1);
        for (int n = 0; n < (half.x > 30 ? 2 : 1); ++n) {
            const float x = half.x > 30 ? (n ? 20.f : -20.f) : 0.f;
            Prop(box, spring ? 9 : 10, {x, -10}, 52, 2);
            Prop(box, spring ? 9 : 10, {x, 16}, 50, 3);
        }
    }
    for (Vec2 p : {Vec2(266, 267), Vec2(897, 446)}) {
        Prop(root_, 11, p, 49, 1)->setOpacity(135);
    }
    // 台面投影位于路径下方，不会吞掉点击或形成额外的碰撞区。
    auto* shadows = DrawNode::create();
    root_->addChild(shadows, 1);
    for (const auto& s : level.stations) {
        const auto p = Screen(s.center);
        const auto half = s.half_size * kScale;
        RoundRect(shadows, p.x - half.x - 1, p.y - half.y - 7, half.x*2 + 5, half.y*2 + 5,
                  8, Color4F(.29f, .12f, .05f, .21f));
        RoundRect(shadows, p.x - half.x, p.y - half.y - 3, half.x*2, half.y*2 + 3,
                  6, Color4F(.23f, .11f, .04f, .54f));
    }
}

void KitchenBoard::Build(const GameSnapshot& state) {
    level_ = state.level_id;
    last_score_ = state.score;
    counters_.clear();
    chefs_.clear();
    root_->removeAllChildren();
    DrawFloor(BuildLevel(*level_));
    path_ = DrawNode::create();
    root_->addChild(path_, 2);
    for (const auto& station : state.stations) {
        Counter c;
        c.root = Group(root_, Screen(station.center), 3);
        c.selection = Group(c.root, Vec2::ZERO, -1);
        Panel(c.selection, -49, -42, 98, 84, theme::Ink, 10);
        Panel(c.selection, -47, -40, 94, 80, theme::Gold, 9, 1);
        c.surface = Sprite::create("counters.png", Tile(0));
        SmoothIcon(c.surface);
        c.surface->setScale(station.half_size.x * 2 * kScale / 250.f);
        c.root->addChild(c.surface);
        if (station.type == StationType::PorkChopSource || station.type == StationType::GreensSource ||
            station.type == StationType::DoughSource) {
            Icon(c.root, StationIcon(station.type), 0, 13, 48);
        }
        c.plaque = Group(c.root, {0, -26}, 7);
        Panel(c.plaque, -35, -11, 70, 21, CounterColor(station.type), 6, 4);
        c.status = Text(c.plaque, StationName(station.type), 0, 0, 16, Color::WHITE);
        c.progress = DrawNode::create();
        c.root->addChild(c.progress, 6);
        c.cargo = Group(c.root, {0, 11}, 5);
        counters_.push_back(c);
    }
    for (const auto& player : state.players) {
        Chef chef;
        chef.root = Group(root_, Screen(player.position), 6);
        const auto color = player.id == 0 ? theme::Blue : theme::Orange;
        auto* shadow = DrawNode::create();
        shadow->drawSolidCircle({0, 0}, 31, 0, 36, Color4F(.22f, .13f, .08f, .23f));
        shadow->drawSolidCircle({0, 4}, 28, 0, 36, Color4F(color));
        shadow->drawSolidCircle({0, 4}, 23, 0, 36, Color4F(theme::Paper));
        shadow->drawSolidCircle({0, 4}, 21, 0, 36, Color4F(.8f, .66f, .5f, 1));
        shadow->setPosition(0, -17);
        shadow->setScaleY(.46f);
        chef.root->addChild(shadow);
        chef.avatar = Sprite::create("chefs.png", Tile(0));
        SmoothIcon(chef.avatar);
        chef.avatar->setScale(78.f / 256);
        chef.root->addChild(chef.avatar, 2);
        chef.name = Text(chef.root, "", 0, -28, 15, Color::WHITE);
        chef.name->enableOutline(Color4B(color), 2);
        chef.hand = Group(chef.root, {25, 16}, 6);
        chefs_.push_back(chef);
    }
}

void KitchenBoard::UpdateCounter(Counter& c, const Station& s, bool selected) {
    c.selection->setVisible(selected);
    c.root->setLocalZOrder(selected ? 5 : 3);
    int tile = static_cast<int>(s.type);
    if (s.item) {
        if (s.type == StationType::CuttingBoard) tile = 10;
        if (s.type == StationType::Assembly) tile = 12;
        if (s.type == StationType::Stove && !s.item->IsBurnt()) tile = 14;
    }
    SetTile(c.surface, c.tile, tile);
    UpdateIcon(c.cargo, c.contents, s.item);
    c.cargo->setPosition(0, s.type == StationType::Stove ? 16 : 11);
    c.cargo->setScale(s.type == StationType::Stove ? .84f : 1.f);
    c.cargo->setRotation(0);
    std::string caption = StationName(s.type);
    c.progress->clear();
    if (s.item && (s.type == StationType::CuttingBoard || s.type == StationType::Stove)) {
        // 加工时进度增长，熟后改为倒计时。焦菜仍可拿走，不能再送去装盘。
        const bool cutting = s.type == StationType::CuttingBoard;
        const bool burnt = s.item->IsBurnt();
        const float seconds = cutting ? kCutSeconds : kCookSeconds;
        float ratio = 1;
        Color tint = theme::Lake;
        if (burnt) {
            caption = "已烧焦";
            tint = theme::Red;
        } else if (s.IsProcessing()) {
            caption = cutting ? "切配中" : "加热中";
            ratio = s.elapsed / seconds;
            tint = theme::Gold;
        } else if (cutting) {
            caption = "已切好";
        } else {
            const float left = std::max(0.f, kBurnSeconds - s.elapsed);
            caption = "快取 " + std::to_string(static_cast<int>(std::ceil(left))) + "s";
            tint = theme::Red;
            ratio = left / (kBurnSeconds - kCookSeconds);
        }
        if (cutting && s.IsProcessing()) {
            c.cargo->setRotation(9.f * std::sin(s.elapsed * 21.f));
        } else if (!cutting && !burnt) {
            // 取自规则时钟，暂停时热气和进度同步冻结。
            for (int i = 0; i < 3; ++i) {
                const float u = std::fmod(s.elapsed * 1.45f + i / 3.f, 1.f);
                c.progress->drawSolidCircle({(i-1)*12.f + 3*std::sin(u*6), 21+u*13},
                    2.f + u*4, 0, 12, Color4F(1,1,1,1-u));
            }
        }
        RoundRect(c.progress, -34, 33, 68, 10, 4, Color4F(theme::Ink));
        RoundRect(c.progress, -32, 35, 64 * std::clamp(ratio, 0.f, 1.f), 6, 3, Color4F(tint));
    } else if (s.item) {
        const auto& item = *s.item;
        if (item.kind == ItemKind::Plate) {
            caption = item.foods.empty() ? "空盘" : "已装盘";
            if (item.foods.size() == 1 && item.foods.front().ingredient == Ingredient::Greens) {
                caption = "青菜盘";
            }
        } else {
            caption = item.IsBurnt() ? "已烧焦" : item.heat == HeatState::Cooked ? "已煮熟" :
                      item.chopped ? "已切好" : "未切配";
        }
    }
    c.status->setString(caption);
}

void KitchenBoard::UpdateChef(Chef& view, const Player& player, bool local, bool playing) {
    const Vec2 p = Screen(player.position) + Vec2(0, -6);
    const Vec2 delta = p - view.root->getPosition();
    view.root->setPosition(p);
    const bool moving = playing && player.connected && delta.lengthSquared() > 0.01F;
    if (moving) view.stride = std::fmod(view.stride + delta.length(), 64.f);
    const int step = moving ? static_cast<int>(view.stride / 16) : 0;
    const bool reverse = step == 3;
    int column = static_cast<int>(player.facing);
    if (reverse && column % 2 == 1) column = 4 - column;
    const int row = player.id * 2 + step % 2;
    SetTile(view.avatar, view.tile, row * 4 + column);
    view.avatar->setFlippedX(reverse);
    view.avatar->setPositionY(13.f + (moving ? std::abs(std::sin(view.stride * .09817f))*3 : 0));
    view.avatar->setOpacity(player.connected ? 255 : 118);
    view.name->setString(!player.connected ? "离线" : local ? "" : "搭档");
    UpdateIcon(view.hand, view.contents, player.held_item, true);
    // 四向持物位置跟随角色，背向时稍偏向一侧以免食物被厨师帽挡住。
    switch (player.facing) {
        case Facing::Right: view.hand->setPosition(27, 0); break;
        case Facing::Left: view.hand->setPosition(-27, 0); break;
        case Facing::Up: view.hand->setPosition(24, 11); break;
        case Facing::Down: view.hand->setPosition(0, -8); break;
    }
}

// 订单槽位在一局中固定。只有补单、换序时重建对应小票，计时仅更新数字和进度。
void KitchenBoard::UpdateOrders(const std::vector<Order>& orders) {
    if (cards_.size() != orders.size()) {
        cards_.clear();
        slips_->removeAllChildren();
        cards_.resize(orders.size());
    }
    if (orders.empty()) return;
    const float step = 948.f / static_cast<float>(orders.size());
    const float w = step - 10;
    for (size_t i = 0; i < orders.size(); ++i) {
        const Order& order = orders[i];
        auto& card = cards_[i];
        if (card.id != order.id || card.recipe != order.recipe) {
            if (card.root) card.root->removeFromParent();
            card.root = Group(slips_, {170.f + i * step, 614}, 1);
            card.id = order.id;
            card.recipe = order.recipe;
            const Recipe& recipe = RecipeBook::Get(order.recipe);
            Panel(card.root, 0, 0, w, 97, theme::Paper);
            // 底部齿孔让订单更像从食堂窗口撕下的小票。
            auto* perforation = DrawNode::create();
            for (float x = 10.f; x < w - 8.f; x += 9.f) {
                perforation->drawSolidCircle({x, 1}, 1.8F, 0, 10, Color4F(theme::Slate));
            }
            card.root->addChild(perforation, 2);
            Icon(card.root, RecipeIcon(order.recipe), 32, 64, 54);
            Text(card.root, recipe.name, 62, 73, 21, theme::Ink, TextHAlignment::LEFT);
            Text(card.root, "#" + std::to_string(order.id) + "   +" + std::to_string(recipe.points),
                 63, 47, 16, theme::Slate, TextHAlignment::LEFT);
            card.clock = Text(card.root, "", w - 11, 62, 22, theme::Lake, TextHAlignment::RIGHT);
            card.urgent = Text(card.root, "加急", w - 28, 84, 16, theme::Red);
            card.urgent->setRotation(-12.f);
            FitText(Text(card.root, recipe.brief, w / 2, 24, 17, theme::Ink), w - 16);
            Panel(card.root, 10, 5, w - 20, 6, theme::Mist, 3);
            card.bar = DrawNode::create();
            card.root->addChild(card.bar, 1);
        }
        const Color tint = order.remaining_seconds < 12 ? theme::Red : theme::Lake;
        card.clock->setString(std::to_string(static_cast<int>(std::ceil(order.remaining_seconds))) + "s");
        card.clock->setTextColor(Color4B(tint));
        card.urgent->setVisible(order.remaining_seconds < 12);
        card.bar->clear();
        const float ratio = std::clamp(order.remaining_seconds / std::max(0.01f, order.initial_seconds), 0.f, 1.f);
        RoundRect(card.bar, 10, 5, (w - 20) * ratio, 6, 3, Color4F(tint));
    }
}

void KitchenBoard::Render(const GameSnapshot& state, int player_id, const Station* nearest) {
    if (level_ != state.level_id || chefs_.size() != state.players.size() ||
        counters_.size() != state.stations.size()) Build(state);
    for (size_t i = 0; i < state.stations.size(); ++i) {
        const Station& station = state.stations[i];
        Counter& counter = counters_[i];
        UpdateCounter(counter, station, nearest == &station);
        // 厨师从南侧靠近时，把可能被帽子挡住的铭牌移到台后。
        const auto obscured = [&](const Station& s) {
            return std::any_of(state.players.begin(), state.players.end(), [&](const Player& p) {
                const float dy = s.center.y - p.position.y;
                return dy > 0 && dy < 97.f && std::abs(s.center.x - p.position.x) < 67.f;
            });
        };
        // 嘉定的纵向双格同时移牌，避免两张铭牌在拼缝处重叠。
        const bool blocked = obscured(station) ||
            std::any_of(state.stations.begin(), state.stations.end(), [&](const Station& other) {
                return other.center.x == station.center.x &&
                       station.center.y - other.center.y == station.half_size.y + other.half_size.y &&
                       obscured(other);
            });
        counter.plaque->setPositionY(blocked ? 36.f : -26.f);
        counter.progress->setPositionY(blocked ? 15.f : 0.f);
        if (station.type == StationType::Serving && state.score > last_score_ && state.phase == Phase::Playing) {
            const Vec2 p = Screen(station.center);
            auto* reward = Text(root_, "+" + std::to_string(state.score - last_score_),
                                p.x, p.y + 52, 28, theme::Orange);
            reward->setLocalZOrder(8);
            reward->enableOutline(Color4B(theme::Paper), 2);
            reward->runAction(Sequence::create(MoveBy::create(.5f, Vec2(0, 22)),
                                               FadeOut::create(.3f), RemoveSelf::create(), nullptr));
        }
    }
    for (size_t i = 0; i < state.players.size(); ++i) {
        const Player& player = state.players[i];
        UpdateChef(chefs_[i], player, player.id == player_id, state.phase == Phase::Playing);
    }
    last_score_ = state.score;
    UpdateOrders(state.orders);
}

}  // namespace kitchen::ui
