#include "KitchenBoard.h"

#include <algorithm>
#include <cmath>
#include "core/Recipe.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

// 世界坐标统一映射到设计分辨率。所有静态墙体、工位和移动角色使用同一变换。
constexpr float kScale = 0.83F;
const Vec2 kOrigin(316, 80);
Vec2 Screen(kitchen::Vec2 p) { return kOrigin + Vec2(p.x, p.y) * kScale; }

Node* Group(Node* parent, Vec2 position, int z) {
    auto* node = Node::create();
    node->setPosition(position);
    parent->addChild(node, z);
    return node;
}

const Color ink(67, 38, 35), cream(255, 241, 207), ruby(162, 54, 30), navy(38, 42, 69);

cocos2d::Rect Tile(int index) {
    constexpr float side = 313.5f;
    return {(index % 4) * side, (index / 4) * side, side, side};
}

void UpdateIcon(Node* slot, int& cached, const std::optional<Item>& item, bool held = false) {
    const int art = item ? int(ItemIcon(*item)) : -1;
    if (cached == art) return;
    cached = art;
    slot->removeAllChildren();
    if (item) Icon(slot, Art(art), 0, 0, held ? 45.f : 51.f);
}

// 原料箱和回收桶是独立木箱；其余工位铺成同色、只留方格缝的连续台面。
void Cabinet(Node* root, StationType type, bool plain = false) {
    using T = StationType;
    const bool box = Supply(type) != Ingredient::None;
    const bool crate = box || type == T::Trash;
    if (!crate) {
        auto* pen = DrawNode::create();
        root->addChild(pen);
        // 屏幕上一格为 74.7 × 59.76；每格向两侧各多铺 0.1 像素，
        // 相邻格共用一条深色缝，既不露地板，也保留方格分区。
        const float halfW = 37.45f;
        const float halfH = 30.0f;
        auto block = [&](float x,float y,float w,float h,Color c,float r) {
            RoundRect(pen,x,y,w,h,r,Color4F(c));
        };
        block(-halfW,-halfH,halfW*2,halfH*2,ink,1);
        block(-halfW+1.7f,-halfH+1.7f,halfW*2-3.4f,halfH*2-3.4f,Color(176,116,76),1);
        block(-halfW+3.0f,-halfH+3.0f,halfW*2-6.0f,halfH*2-6.0f,cream,1);
        // 同一张台面加一道很淡的亮边，不按设备区分材质。
        block(-halfW+4.0f,halfH-6.0f,halfW*2-8.0f,1.5f,Color(255,250,236),0);
        if (plain) return;
        if (type == T::Staging) return;
        Icon(root, StationIcon(type), 0, 8, 46.f, 1);
        return;
    }
    const Color rim = box ? Color(198,114,54) : Color(131,129,139);
    const Color top = box ? Color(120,65,41) : Color(209,204,205);
    auto* pen = DrawNode::create();
    root->addChild(pen);
    RoundRect(pen, -35,-39,76,68,4,Color4F(.12f,.15f,.25f,.32f));
    auto block = [&](float x,float y,float w,float h,Color c,float r=1) {
        RoundRect(pen,x,y,w,h,r,Color4F(c));
    };
    block(-37,-31,74,62,ink,3);
    block(-34,-29,68,27,box ? Color(192,103,47) : Color(163,58,37));
    block(-31,-27,62,21,box ? Color(229,144,61) : Color(196,73,43));
    block(-37,-10,74,40,ink,4);
    block(-35,-8,70,36,rim,3);
    block(-34,-6,68,33,cream,2);
    block(-32,-5,64,30,top,2);
    if (!plain) Icon(root, StationIcon(type), 0, 12, box ? 53.f : 52.f, 1);
}

}  // namespace

void KitchenBoard::Attach(Node* parent) {
    root_ = Group(parent, Vec2::ZERO, 1);
    slips_ = Group(parent, Vec2::ZERO, 4);
}

// 点按区域覆盖图标和下方文字，目标用稳定编号表示，不能跨帧保存工位的指针。
int KitchenBoard::StationAt(Vec2 tap, const std::vector<Station>& stations) const {
    for (const auto& s : stations) {
        if (s.type == StationType::Customer && tap.x >= 12 && tap.x < 316 &&
            tap.y >= 317 && tap.y <= 418) return s.id;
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
    auto* scene = Sprite::create(spring ? "spring-floor.png" : "autumn-floor.png");
    scene->setScale(1280 / scene->getContentSize().width, 720 / scene->getContentSize().height);
    scene->setPosition({640,360});
    root_->addChild(scene,-2);
    const std::string name = spring ? "同济老友饭" : "秋谷面包房";
    Text(root_, name, 168, 649, 36, ink)->enableBold();
    Text(root_, name, 168, 653, 36, cream)->enableBold();
}

void KitchenBoard::Build(const GameSnapshot& state) {
    root_->removeAllChildren();
    slips_->removeAllChildren();
    level_ = state.level_id;
    auto level = BuildLevel(state.level_id, state.menu);
    menu_ = state.menu;
    capacity_ = level.max_orders;
    queue_number_ = 0;
    last_revenue_ = state.revenue;
    DrawFloor(level);
    // 整圈台面的空转角只画素面，不产生可交互工位；有真实工位的转角跳过。
    for (const kitchen::Vec2 corner : {kitchen::Vec2{45, 92}, kitchen::Vec2{1035, 92},
                                       kitchen::Vec2{45, 524}, kitchen::Vec2{1035, 524}}) {
        const bool occupied = std::any_of(state.stations.begin(), state.stations.end(),
            [&](const Station& station) { return station.center.x == corner.x && station.center.y == corner.y; });
        if (occupied) continue;
        auto* root = Group(root_, Screen(corner), 2);
        auto* base = Group(root, Vec2::ZERO, 0);
        Cabinet(base, StationType::Staging, true);
    }
    students_ = Group(root_, Vec2::ZERO, 2);
    path_ = DrawNode::create();
    root_->addChild(path_, 1);
    counters_.assign(state.stations.size(), {});
    for (size_t i = 0; i < counters_.size(); ++i) {
        auto& c = counters_[i];
        const auto& station = state.stations[i];
        c.root = Group(root_, Screen(station.center), 3);
        auto* base = Group(c.root,Vec2::ZERO,0);
        Cabinet(base, station.type);
        // 整列工位共用接缝。上行的铭牌最后画，避免下行设备挡住文字。
        const bool stacked = std::any_of(state.stations.begin(),state.stations.end(),[&](const Station& other){
            return other.center.x == station.center.x && other.center.y == station.center.y + 72;
        });
        if (stacked) {
            base->setScaleY(.89f);
            base->setPositionY(-1);
        }
        c.cargo = Group(c.root, {0,12}, 3);
        c.selection = Group(c.root, Vec2::ZERO, 4);
        auto* glow = DrawNode::create();
        glow->drawRect({-36,-33},{36,33},Color4F(theme::Gold));
        glow->drawRect({-35,-32},{35,32},Color4F(Color::WHITE));
        glow->drawRect({-34,-31},{34,31},Color4F(theme::Gold));
        c.selection->addChild(glow);
        c.plaque = Group(c.root, {0,-20}, 6);
        const bool platform = station.type == StationType::Staging;
        if (!platform) {
            Panel(c.plaque,-30,-9,60,18,ink,3);
            Panel(c.plaque,-29,-8,58,16,cream,2);
            FitText(Text(c.plaque,StationName(station.type),0,0,14,ink),55);
        }
        c.progress = DrawNode::create();
        root_->addChild(c.progress,8);
        c.progress->setPosition(Screen(station.center));
        c.status = Text(c.progress,"",0,44,13,Color::WHITE);
    }
    chefs_.assign(state.players.size(), {});
    for (size_t i=0; i<chefs_.size(); ++i) {
        auto& c = chefs_[i];
        const auto tint = i == 0 ? Color(30,105,214) : Color(239,89,23);
        c.root = Group(root_, Vec2::ZERO, 4);
        auto* ring = DrawNode::create();
        ring->drawSolidCircle(Vec2::ZERO,34,0,44,Color4F(Color::WHITE));
        ring->drawSolidCircle(Vec2::ZERO,32,0,44,Color4F(tint));
        ring->drawSolidCircle(Vec2::ZERO,28,0,44,Color4F(Color::WHITE));
        ring->drawSolidCircle(Vec2::ZERO,26,0,44,Color4F(.31f,.35f,.37f,.62f));
        ring->setScaleY(.39f);
        ring->setPositionY(-19);
        c.root->addChild(ring);
        c.avatar = Sprite::create("pixelchef.png",Tile(0));
        c.avatar->setScale(107.f/313.5f);
        c.root->addChild(c.avatar,1);
        c.hand = Group(c.root,Vec2::ZERO,3);
        auto* flag = Group(c.root,{0,74},4);
        Panel(flag,-19,-10,38,20,Color::WHITE,4);
        Panel(flag,-17,-8,34,16,tint,3);
        c.name = Text(flag,"",0,0,14,Color::WHITE);
    }
    cards_.assign(capacity_, {});
    for (int i=0; i<capacity_; ++i) {
        cards_[i].root = Group(slips_, {312 + i*(753.f/capacity_),641}, 1);
    }
}

void KitchenBoard::UpdateCounter(Counter& c, const Station& s, bool selected) {
    c.selection->setVisible(selected);
    UpdateIcon(c.cargo,c.contents,s.item);
    c.progress->clear();
    c.status->setVisible(s.item.has_value());
    if (!s.item) return;
    const auto* rule = CurrentProcess(s);
    std::string label = DescribeItem(&*s.item);
    Color tint = theme::Lake;
    float ratio = -1;
    const bool machine = rule || s.type == StationType::Wok || s.type == StationType::Mixer;
    c.cargo->setScale(machine ? .62f : 1.f);
    c.cargo->setPosition(machine ? Vec2(17,7) : Vec2(0,11));
    if (s.item->IsBurnt()) {
        label = "已烧焦";
        tint = theme::Red;
    } else if (rule) {
        if (!s.portions) {
            ratio = s.elapsed / rule->seconds;
            label = rule->verb;
        } else if (rule->grace) {
            const float left = rule->seconds + rule->grace - s.elapsed;
            label = "快取 " + std::to_string(int(std::ceil(left))) + "s";
            ratio = left / rule->grace;
            tint = theme::Red;
        } else if (rule->portions > 1) {
            label = "剩 " + std::to_string(s.portions) + " 份饭";
        }
    } else if (s.type == StationType::Wok || s.type == StationType::Mixer) {
        label = "差" + IngredientName(MissingInput(s.type,s.item->ingredient));
        tint = theme::Orange;
    }
    RoundRect(c.progress,-36,35,72,19,4,Color4F(ink));
    RoundRect(c.progress,-35,36,70,17,3,Color4F(tint));
    c.status->setString(label);
    FitText(c.status,67);
    if (ratio >= 0) {
        RoundRect(c.progress,-33,28,66,8,2,Color4F(ink));
        RoundRect(c.progress,-31,30,62*std::clamp(ratio,0.f,1.f),4,1,Color4F(theme::Gold));
    }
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
    const int tile = row * 4 + column;
    if (view.tile != tile) {
        view.tile = tile;
        view.avatar->setTextureRect(Tile(tile));
    }
    view.avatar->setFlippedX(reverse);
    view.avatar->setPositionX(column == 0 ? (reverse ? 6.f : -6.f) : 0.f);
    view.avatar->setPositionY(22.f + (moving ? std::abs(std::sin(view.stride * .09817f))*3 : 0));
    view.avatar->setOpacity(player.connected ? 255 : 118);
    view.name->setString(!player.connected ? "离线" : player.id == 0 ? "P1" : "P2");
    view.name->getParent()->setVisible(chefs_.size()>1 || !local);
    view.name->getParent()->setPositionY(player.position.y > 392 ? -40.f : 74.f);
    UpdateIcon(view.hand, view.contents, player.held_item, true);
    // 四向持物位置跟随角色，背向时稍偏向一侧以免食物被厨师帽挡住。
    switch (player.facing) {
        case Facing::Right: view.hand->setPosition(31, 4); break;
        case Facing::Left: view.hand->setPosition(-31, 4); break;
        case Facing::Up: view.hand->setPosition(29, 16); break;
        case Facing::Down: view.hand->setPosition(0, -8); break;
    }
}

// 左上角展示本局选定的今日菜单；下一位的请求放在手边，已接订单才上小票墙。
void KitchenBoard::DrawQueue() {
    students_->removeAllChildren();
    Text(students_, "今日菜单 · " + std::to_string(menu_.size()) + " 道", 164, 594, 15, ink)->enableBold();
    for (size_t i=0; i<menu_.size(); ++i) {
        const auto& dish = RecipeBook::Get(menu_[i]);
        const float y = 565.f - 37.f * static_cast<float>(i);
        Panel(students_,46,y-17,237,34,Color(255,241,207),6);
        Panel(students_,48,y-15,233,30,Color(255,250,232),4);
        if (i + 1 < menu_.size()) Panel(students_,52,y-19,225,1,Color(214,151,102),0);
        Icon(students_,RecipeIcon(dish.id),76,y,38);
        Text(students_,dish.name,107,y,19,ink,TextHAlignment::LEFT)->enableBold();
        Text(students_,std::to_string(dish.price)+"元",271,y,18,ruby,TextHAlignment::RIGHT)->enableBold();
    }
    const auto& first = RecipeBook::Get(menu_[(queue_number_-1)%menu_.size()]);
    Panel(students_,12,341,150,64,ink,7);
    Panel(students_,14,343,146,60,cream,6);
    Text(students_,"第 "+std::to_string(queue_number_)+" 位同学",87,389,14,ruby);
    Text(students_,first.name,87,363,20,ink)->enableBold();
    prompt_ = Group(students_,{270,397},5);
    Panel(prompt_,-35,-13,70,26,navy,5);
    request_ = Text(prompt_,"E 接单",0,0,16,Color::WHITE);
}

void KitchenBoard::UpdateOrders(const GameSnapshot& state) {
    const bool advanced = queue_number_ && state.next_customer > queue_number_;
    if (queue_number_ != state.next_customer) {
        queue_number_ = state.next_customer;
        DrawQueue();
    }
    request_->setString(state.orders.size() >= cards_.size() ? "单已满" : "E 接单");
    const float w = 753.f/capacity_ - 7;
    for (size_t i=0; i<cards_.size(); ++i) {
        auto& card = cards_[i];
        const Order* o = i < state.orders.size() ? &state.orders[i] : nullptr;
        if (!o) {
            if (card.id || !card.root->getChildrenCount()) {
                card.id = 0;
                card.root->removeAllChildren();
                Panel(card.root,0,0,w,72,Color(79,80,104),5);
                Text(card.root,i==0 ? "左侧窗口接单" : "空票位",w/2,36,17,theme::Mist);
            }
            continue;
        }
        if (card.id != o->id) {
            card.id = o->id;
            card.root->removeAllChildren();
            const auto& dish = RecipeBook::Get(o->recipe);
            auto* paper = Panel(card.root,0,0,w,72,Color(255,245,223),5);
            for (float x=7; x<w-4; x+=10) {
                for (float y : {0.f,72.f})
                    paper->drawSolidRect({x,y-2},{x+4,y+2},Color4F(navy));
            }
            Icon(card.root,RecipeIcon(dish.id),26,41,46);
            FitText(Text(card.root,dish.name,54,51,20,ink,TextHAlignment::LEFT),w-107);
            FitText(Text(card.root,dish.brief,54,29,15,ink,TextHAlignment::LEFT),w-60);
            card.clock = Text(card.root,"",w-7,51,18,theme::Lake,TextHAlignment::RIGHT);
            card.clock->enableBold();
            card.bar = DrawNode::create();
            card.root->addChild(card.bar,3);
            if (advanced && o->id+1 == queue_number_) {
                auto* handoff = Group(slips_,{261,365},8);
                Panel(handoff,-26,-20,52,40,ink,4);
                Panel(handoff,-24,-18,48,36,cream,3);
                Icon(handoff,RecipeIcon(o->recipe),0,0,40);
                handoff->runAction(Sequence::create(MoveTo::create(.14f,{353,366}),
                    MoveTo::create(.31f,card.root->getPosition()+Vec2(25,41)),RemoveSelf::create(),nullptr));
            }
        }
        const float ratio = o->remaining_seconds / o->initial_seconds;
        const Color color = ratio < .25f ? theme::Red : ratio < .55f ? theme::Orange : theme::Lake;
        card.clock->setString(std::to_string(int(std::ceil(o->remaining_seconds)))+"s");
        card.clock->setTextColor(Color4B(color));
        card.bar->clear();
        RoundRect(card.bar,10,7,w-20,9,4,Color4F(ink));
        RoundRect(card.bar,11,8,w-22,7,3,Color4F(cream));
        RoundRect(card.bar,11,8,(w-22)*ratio,7,3,Color4F(color));
    }
}

void KitchenBoard::Render(const GameSnapshot& state, int player_id, const Station* nearest) {
    if (level_ != state.level_id || menu_ != state.menu || chefs_.size() != state.players.size() ||
        counters_.size() != state.stations.size()) Build(state);
    for (size_t i = 0; i < state.stations.size(); ++i) {
        const Station& station = state.stations[i];
        Counter& counter = counters_[i];
        UpdateCounter(counter, station, nearest == &station);
        const auto center = Screen(station.center);
        const bool lower = state.level_id == LevelId::IslandKitchen && station.center.y == 254;
        const bool right = station.center.x == 1075;
        const bool left = station.center.x == 45;
        // 窗口和右墙只有一个方向能站人，把状态写在柜门，避开厨师的脸。
        const bool side = left || right;
        const Vec2 offset = side ? Vec2(0,-62) : lower ? Vec2(0,-86) : Vec2::ZERO;
        counter.progress->setPosition(center+offset);
        // 玩家在上方时露出前沿，在下方时把手持物放到柜台前。
        bool behind = std::any_of(state.players.begin(),state.players.end(),[&](const Player& p){
            return p.position.y > station.center.y+40 && p.position.y < station.center.y+100 &&
                   std::abs(p.position.x-station.center.x) < 46;
        });
        counter.root->setLocalZOrder(behind ? 5 : 3);
        const bool south = station.center.y == 524 && std::any_of(
            state.players.begin(),state.players.end(),[&](const Player& p){
                return p.position.y > 405 && std::abs(p.position.x-station.center.x) < 64;
            });
        counter.plaque->setPositionY(south && !station.item ? 37.f : -20.f);
        if (station.type == StationType::Serving && state.revenue > last_revenue_ && state.phase == Phase::Playing) {
            const Vec2 p = Screen(station.center);
            auto* reward = Text(root_, "+¥" + std::to_string(state.revenue - last_revenue_),
                                p.x - 75, p.y + 14, 26, theme::Orange);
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
    last_revenue_ = state.revenue;
    UpdateOrders(state);
}

}  // namespace kitchen::ui
