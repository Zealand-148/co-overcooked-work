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
        case StationType::Serving: return theme::Orange;
        case StationType::Assembly: return theme::Lake;
        case StationType::Trash: return theme::Slate;
        case StationType::Stove:
        case StationType::CuttingBoard: return Color(135, 74, 43);
        default: return theme::Blue;
    }
}

// 工位或手中物品不变时复用 Sprite。图标与食材的状态文字分别更新。
void UpdateIcon(Node* slot, std::optional<Art>& cached, const std::optional<Item>& item) {
    slot->setVisible(item.has_value());
    if (!item) return;
    const Art icon = ItemIcon(*item);
    if (cached == icon) return;
    cached = icon;
    slot->removeAllChildren();
    auto* ring = DrawNode::create();
    ring->drawSolidCircle(Vec2::ZERO, 19, 0, 24, Color4F(theme::Ink));
    ring->drawSolidCircle(Vec2::ZERO, 17, 0, 24, Color4F(theme::Paper));
    slot->addChild(ring);
    Icon(slot, icon, 0, 0, 29);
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
        if (cocos2d::Rect(p.x - 41, p.y - 46, 82, 87).containsPoint(tap)) return s.id;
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

    for (const auto& wall : level.walls) {
        const Vec2 p = Screen(wall.center);
        const float dx = wall.half_size.x * kScale, dy = wall.half_size.y * kScale;
        auto* island = Group(root_, p, 2);
        Panel(island, -dx, -dy - 4, dx * 2, dy * 2 + 4, theme::Ink);
        Panel(island, -dx + 2, -dy + 3, dx * 2 - 4, dy * 2 - 5, wood);
        Panel(island, -dx + 5, -dy + 10, dx * 2 - 10, dy * 2 - 16, theme::Paper, 8);
        if (spring) {
            Icon(island, Art::Blossom, -75, 2, 35);
            Icon(island, Art::Blossom, 75, 2, 35);
            Text(island, "同 舟 共 济", 0, 3, 22, theme::Blue);
        } else {
            Icon(island, Art::Ginkgo, 0, dy - 32, 38);
            Text(island, wall.center.x < 600 ? "同\n舟" : "共\n济", 0, -14, 25, theme::Ink);
        }
    }
}

void KitchenBoard::Build(const GameSnapshot& state) {
    level_ = state.level_id;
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
        Panel(c.selection, -44, -53, 88, 98, theme::Orange, 19);
        Panel(c.selection, -41, -50, 82, 92, theme::Gold, 16);
        Panel(c.root, -33, -30, 66, 64, theme::Ink, 12);
        Panel(c.root, -31, -26, 62, 58, Color(219, 166, 107), 11);
        Panel(c.root, -30, -20, 60, 51, theme::Paper, 9);
        Icon(c.root, StationIcon(station.type), 0, 7, 52);
        Panel(c.root, -37, -44, 74, 25, CounterColor(station.type), 8, 4);
        c.status = Text(c.root, StationName(station.type), 0, -31, 17, Color::WHITE);
        c.progress = DrawNode::create();
        c.root->addChild(c.progress, 6);
        c.cargo = Group(c.root, {31, 26}, 7);
        counters_.push_back(c);
    }
    for (const auto& player : state.players) {
        Chef chef;
        chef.root = Group(root_, Screen(player.position), 4);
        auto* shadow = DrawNode::create();
        shadow->drawSolidCircle({0, -12}, 31, 0, 24, Color4F(0.13F, 0.10F, 0.05F, 0.25F));
        shadow->setScaleY(0.46F);
        chef.root->addChild(shadow);
        // 搪瓷托盘式站位环：颜色和碗上的配菜同时区分两名玩家，离线时仍能靠轮廓找到位置。
        auto* coaster = DrawNode::create();
        coaster->drawSolidCircle({0, -12}, 27, 0, 32, Color4F(theme::Paper));
        coaster->drawCircle({0, -12}, 27, 0, 32, false, Color4F(theme::Ink));
        coaster->drawCircle({0, -12}, 23, 0, 32, false,
                            Color4F(player.id == 0 ? theme::Blue : theme::Orange));
        coaster->setScaleY(0.43F);
        chef.root->addChild(coaster, 0);
        chef.avatar = Icon(chef.root, player.id == 0 ? Art::ChefBlue : Art::ChefOrange, 0, 12, 64);
        Panel(chef.root, -23, -37, 46, 21, player.id == 0 ? theme::Blue : theme::Orange, 10, 4);
        chef.name = Text(chef.root, "", 0, -26, 15, Color::WHITE);
        chef.hand = Group(chef.root, {25, 16}, 6);
        chefs_.push_back(chef);
    }
}

void KitchenBoard::UpdateCounter(Counter& c, const Station& s, bool selected) {
    c.selection->setVisible(selected);
    UpdateIcon(c.cargo, c.contents, s.item);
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
        RoundRect(c.progress, -34, 34, 68, 10, 4, Color4F(theme::Ink));
        RoundRect(c.progress, -32, 36, 64 * std::clamp(ratio, 0.f, 1.f), 6, 3, Color4F(tint));
        c.cargo->setPosition({39, 8});
    } else if (s.item) {
        caption = s.item->kind == ItemKind::Plate ? "有餐盘" : IngredientName(s.item->ingredient);
    }
    c.status->setString(caption);
}

void KitchenBoard::UpdateChef(Chef& view, const Player& player, bool local, bool playing) {
    const Vec2 p = Screen(player.position);
    const Vec2 delta = p - view.root->getPosition();
    view.root->setPosition(p);
    if (delta.x != 0) view.avatar->setFlippedX(delta.x < 0);
    // 只在实际发生位移时轻微摆动，撞墙、断线或暂停立即停步。
    const bool moving = playing && player.connected && delta.lengthSquared() > 0.01F;
    view.avatar->setRotation(moving ? 5.f * std::sin((p.x + p.y * 1.4F) * 0.13F) : 0.f);
    view.avatar->setOpacity(player.connected ? 255 : 118);
    view.name->setString(!player.connected ? "离线" : local ? "你" : "搭档");
    UpdateIcon(view.hand, view.contents, player.held_item);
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
        UpdateCounter(counters_[i], state.stations[i], nearest == &state.stations[i]);
    }
    for (size_t i = 0; i < state.players.size(); ++i) {
        const Player& player = state.players[i];
        UpdateChef(chefs_[i], player, player.id == player_id, state.phase == Phase::Playing);
        // 手持图标朝工位的反方向摆，尽量避开台面和加工进度。
        if (player.held_item) {
            const auto* adjacent = NearestStation(player, state.stations);
            const bool left = adjacent && adjacent->center.x > player.position.x;
            const bool below = adjacent && adjacent->center.y > player.position.y;
            chefs_[i].hand->setPosition({left ? -31.f : 31.f, below ? -4.f : 15.f});
        }
    }
    UpdateOrders(state.orders);
}

}  // namespace kitchen::ui
