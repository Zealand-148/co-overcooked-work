#include "Widgets.h"

#include <array>
#include <cmath>
#include "core/Recipe.h"
#include "ui/GameAudio.h"
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
#include <jni.h>
#include "platform/android/jni/JniHelper.h"
#endif

USING_NS_CC;

namespace kitchen::ui {

Art RecipeIcon(RecipeId id) {
    switch (id) {
        case RecipeId::BraisedChop: return Art::BraisedChop;
        case RecipeId::OilNoodles: return Art::OilNoodles;
        case RecipeId::AlumniCombo: return Art::AlumniCombo;
        case RecipeId::NanchangNoodles: return Art::NanchangNoodles;
    }
    return Art::Plates;
}

Art StationIcon(StationType type) {
    switch (type) {
        case StationType::PorkChopSource: return Art::PorkChop;
        case StationType::GreensSource: return Art::Greens;
        case StationType::DoughSource: return Art::Dough;
        case StationType::PlateSource: return Art::Plates;
        case StationType::CuttingBoard: return Art::Board;
        case StationType::Stove: return Art::Stove;
        case StationType::Assembly: return Art::Assembly;
        case StationType::Serving: return Art::Bell;
        case StationType::Trash: return Art::Bin;
        case StationType::Staging: return Art::Board;
    }
    return Art::Bell;
}

Art ItemIcon(const Item& item) {
    if (item.kind == ItemKind::Food) {
        if (item.ingredient == Ingredient::Dough) return Art::Dough;
        return item.ingredient == Ingredient::Greens ? Art::Greens : Art::PorkChop;
    }
    // 菜品识别复用 RecipeBook，界面无需另存一份配方。
    for (const auto& recipe : RecipeBook::All()) {
        if (RecipeBook::Matches(item, recipe.id)) return RecipeIcon(recipe.id);
    }
    return Art::Plates;
}

// 图标和校徽的尺寸均为二次幂。给缓存中的纹理生成一次缩小层级，
// 防止细线在订单小图、角色移动和缩放时闪烁。两张非二次幂版画不使用本函数。
void SmoothIcon(Sprite* sprite) {
    auto* texture = sprite->getTexture();
    if (texture->hasMipmaps()) return;
    texture->generateMipmap();
    using namespace cocos2d::backend;
    texture->setTexParameters({SamplerFilter::LINEAR, SamplerFilter::LINEAR_MIPMAP_LINEAR,
                               SamplerAddressMode::CLAMP_TO_EDGE, SamplerAddressMode::CLAMP_TO_EDGE});
}

Sprite* Icon(Node* parent, Art art, float x, float y, float size, int z) {
    // 食材与工位是 4×4 图集，角色是 2×1 图集。行列以左上角为原点。
    constexpr int first_bowl = static_cast<int>(Art::ChefBlue);
    const int index = static_cast<int>(art);
    const bool bowl = index >= first_bowl;
    const int local = bowl ? index - first_bowl : index;
    const cocos2d::Rect tile((local % 4) * 256.f, (local / 4) * 256.f, 256, 256);
    auto* sprite = Sprite::create(bowl ? "bowls.png" : "canteen.png", tile);
    SmoothIcon(sprite);
    sprite->setPosition({x, y});
    sprite->setScale(size / tile.size.width);
    parent->addChild(sprite, z);
    return sprite;
}

// 版画与游戏底色分开，关卡内不重复铺放封面文字。
void Poster(Node* parent, LevelId level) {
    auto* picture = Sprite::create(level == LevelId::SunnyKitchen ? "siping.png" : "jiading.png");
    picture->setScale(720.f / picture->getContentSize().width);
    picture->setPosition({360, 360});
    parent->addChild(picture, -5);
}

void Campus(Node* parent, LevelId level) {
    const bool spring = level == LevelId::SunnyKitchen;
    auto* pen = Panel(parent, 0, 0, 1280, 720, spring ? Color(47, 138, 158) : Color(182, 105, 62), 0);
    // 延续封面印刷网点。整张底纹随关卡构建一次，避免帧循环创建节点。
    for (int y = 0; y < 610; y += 16) {
        for (int x = 4 + (y % 32) / 2; x < 1280; x += 16) {
            if (x > 175 && x < 1105 && y > 112 && y < 590) continue;
            pen->drawSolidCircle({static_cast<float>(x), static_cast<float>(y)}, 1.6F, 0, 6,
                                 Color4F(1, 0.95F, 0.78F, 0.26F));
        }
    }
}

Label* Text(Node* parent, const std::string& text, float x, float y, float size,
            Color color, TextHAlignment alignment) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    const char* font = "Microsoft YaHei";
#else
    const char* font = "sans-serif";
#endif
    auto* label = Label::createWithSystemFont(text, font, size);
    label->setPosition({x, y});
    label->setTextColor(Color4B(color));
    label->setAlignment(alignment);
    if (alignment == TextHAlignment::LEFT) label->setAnchorPoint({0, 0.5F});
    if (alignment == TextHAlignment::RIGHT) label->setAnchorPoint({1, 0.5F});
    parent->addChild(label, 5);
    return label;
}

// 长错误信息与不同平台的字宽均可能超出可用空间。每次从未缩放宽度重新计算。
void FitText(Label* label, float width) {
    label->setScale(std::min(1.f, width / std::max(1.f, label->getContentSize().width)));
}

void RoundRect(DrawNode* pen, float x, float y, float w, float h, float radius, Color4F fill) {
    if (w <= 0 || h <= 0) return;
    const float r = std::min({radius, w / 2, h / 2});
    if (r <= 0) {
        pen->drawSolidRect({x, y}, {x + w, y + h}, fill);
        return;
    }
    // 用一个凸多边形绘制圆角，避免半透明矩形拼接处重复着色。
    const Vec2 centers[]{{x + w - r, y + h - r}, {x + r, y + h - r},
                         {x + r, y + r}, {x + w - r, y + r}};
    std::array<Vec2, 28> points;
    size_t n = 0;
    for (int corner = 0; corner < 4; ++corner) {
        for (int i = 0; i <= 6; ++i) {
            const float a = (corner * 6 + i) * 3.14159265F / 12;
            points[n++] = centers[corner] + Vec2(std::cos(a), std::sin(a)) * r;
        }
    }
    pen->drawSolidPoly(points.data(), static_cast<int>(n), fill);
}

DrawNode* Panel(Node* parent, float x, float y, float w, float h, Color fill, float radius, int z) {
    auto* pen = DrawNode::create();
    RoundRect(pen, x, y, w, h, radius, Color4F(fill));
    parent->addChild(pen, z);
    return pen;
}

void Ticket(Node* parent, float x, float y, float w, float h) {
    auto* pen = DrawNode::create();
    parent->addChild(pen, -1);
    RoundRect(pen, x + 3, y - 8, w, h, 30, Color4F(0.04F, 0.15F, 0.22F, 0.32F));
    RoundRect(pen, x - 2, y - 2, w + 4, h + 4, 31, Color4F(theme::Ink));
    RoundRect(pen, x, y, w, h, 30, Color4F(theme::Paper));
}

Button* Button::Create(const std::string& text, const Vec2& position, const Size& size,
                       std::function<void()> callback, Color color) {
    auto* button = new (std::nothrow) Button();
    if (button && button->Init(text, position, size, std::move(callback), color)) {
        button->autorelease();
        return button;
    }
    delete button;
    return nullptr;
}

bool Button::Hit(Touch* touch) const {
    // getBoundingBox() 属于父节点空间，直接拿世界坐标比较会使子菜单错位。
    for (const Node* p = this; p; p = p->getParent()) {
        if (!p->isVisible()) return false;
    }
    return cocos2d::Rect(Vec2::ZERO, getContentSize()).containsPoint(convertToNodeSpace(touch->getLocation()));
}

bool Button::Init(const std::string& text, const Vec2& position, const Size& size,
                  std::function<void()> callback, Color color) {
    if (!LayerColor::initWithColor(Color4B(0, 0, 0, 0), size.width, size.height)) return false;
    setPosition(position);
    setAnchorPoint({0, 0});
    callback_ = std::move(callback);
    face_ = DrawNode::create();
    addChild(face_);
    SetFill(color);
    label_ = Text(this, text, size.width / 2, size.height / 2 + 1,
                  std::min(26.f, size.height * 0.38F), Color::WHITE);
    FitText(label_, size.width - 16);
    auto* listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](Touch* touch, Event*) {
        if (finger_ >= 0 || !Hit(touch)) return false;
        finger_ = touch->getID();
        face_->setPositionY(-3);
        label_->setPositionY(getContentSize().height / 2 - 2);
        return true;
    };
    listener->onTouchEnded = [this](Touch* touch, Event*) {
        if (touch->getID() != finger_) return;
        CancelPress();
        // 回调可能关闭弹窗并释放本按钮。拷贝后执行，回调之后不再访问 this。
        if (Hit(touch) && callback_) {
            GameAudio::PlayUiClick();
            auto invoke = callback_;
            invoke();
        }
    };
    listener->onTouchCancelled = [this](Touch* touch, Event*) {
        if (touch->getID() == finger_) CancelPress();
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    return true;
}

void Button::CancelPress() {
    finger_ = -1;
    face_->setPositionY(0);
    label_->setPositionY(getContentSize().height / 2 + 1);
}

void Button::SetText(const std::string& text) {
    if (label_->getString() == text) return;
    label_->setString(text);
    FitText(label_, getContentSize().width - 16);
}

void Button::SetFill(Color color) {
    if (fill_ == color) return;
    fill_ = color;
    face_->clear();
    const Size size = getContentSize();
    RoundRect(face_, 0, -4, size.width, size.height, 16, Color4F(theme::Ink));
    RoundRect(face_, 0, 0, size.width, size.height, 16, Color4F(color));
}

// 监听器随弹窗按钮销毁，按 M 和点按开关会同步更新当前可见文字。
void AddMusicSwitch(Node* parent, const Vec2& position, const Size& size) {
    const auto caption = [] { return GameAudio::MusicEnabled() ? "音乐：开" : "音乐：关"; };
    auto* toggle = Button::Create(caption(), position, size, GameAudio::ToggleMusic, theme::Ink);
    parent->addChild(toggle);
    auto* listener = EventListenerCustom::create(GameAudio::kMusicChanged,
        [toggle, caption](EventCustom*) { toggle->SetText(caption()); });
    toggle->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, toggle);
}

void AddModalShield(Node* parent) {
    // 整个弹窗处于场景上方，遮罩在弹窗最底层，既拦截穿透点击又不遮正文。
    auto* shield = LayerColor::create(Color4B(7, 30, 51, 184), 1280, 720);
    parent->addChild(shield, -10);
    auto* listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    // Cocos 的触摸派发不会自动跳过不可见节点，隐藏连接面板时必须主动放行。
    listener->onTouchBegan = [parent](Touch*, Event*) { return parent->isVisible(); };
    parent->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, shield);
}

std::string DescribeItem(const Item* item) {
    if (!item) return "空手";
    if (item->kind == ItemKind::Plate) return RecipeBook::PlateDescription(*item);
    const std::string state = item->heat == HeatState::Burnt ? "烧焦" :
        item->heat == HeatState::Cooked ? "已熟" : item->chopped ? "已切" : "未切";
    return IngredientName(item->ingredient) + " · " + state;
}

// 逐位限制长度，拒绝正负号、空白、端口和不完整的地址。
bool IsValidIpv4(const std::string& host) {
    int parts = 1, digits = 0, value = 0;
    bool nonzero = false;
    for (char c : host) {
        if (c == '.') {
            if (digits == 0 || ++parts > 4) return false;
            digits = value = 0;
        } else {
            if (c < '0' || c > '9' || ++digits > 3 || (digits > 1 && value == 0)) return false;
            value = value * 10 + c - '0';
            if (value > 255) return false;
            nonzero |= value != 0;
        }
    }
    return parts == 4 && digits > 0 && nonzero;
}

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
// Windows 专有网络 API 隔离在桌面入口，避免平台头文件进入跨平台 UI。
std::string DesktopIpv4();
#endif

// JNI 只在安卓端参与编译。复制到 std::string 后及时归还 JVM 字符串和局部引用。
void ShowLocalIpv4(std::function<void(const std::string&)> callback) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
    cocos2d::JniMethodInfo method;
    if (cocos2d::JniHelper::getStaticMethodInfo(method, "org/cocos2dx/cpp/AppActivity",
                                                "getLocalIpAddress", "()Ljava/lang/String;")) {
        auto java_string = static_cast<jstring>(method.env->CallStaticObjectMethod(method.classID, method.methodID));
        if (java_string != nullptr) {
            const char* chars = method.env->GetStringUTFChars(java_string, nullptr);
            const std::string result = chars == nullptr ? "无法获取" : chars;
            if (chars != nullptr) method.env->ReleaseStringUTFChars(java_string, chars);
            method.env->DeleteLocalRef(java_string);
            method.env->DeleteLocalRef(method.classID);
            callback(result);
            return;
        }
        method.env->DeleteLocalRef(method.classID);
    }
#elif (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    callback(DesktopIpv4());
    return;
#endif
    callback("手机设置 > WLAN 中查看 IP");
}

}  // namespace kitchen::ui
