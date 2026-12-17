#include "Widgets.h"

#include <cstdio>

#include "core/Recipe.h"
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
#include <jni.h>
#include "platform/android/jni/JniHelper.h"
#endif

namespace kitchen::ui {

cocos2d::Label* Text(cocos2d::Node* parent, const std::string& text, float x, float y,
                     float size, cocos2d::Color3B color, cocos2d::TextHAlignment alignment) {
    cocos2d::Label* label = cocos2d::Label::createWithSystemFont(text, "sans-serif", size);
    label->setPosition({x, y});
    label->setTextColor(cocos2d::Color4B(color));
    label->setAlignment(alignment);
    if (alignment == cocos2d::TextHAlignment::LEFT) label->setAnchorPoint({0, 0.5F});
    if (alignment == cocos2d::TextHAlignment::RIGHT) label->setAnchorPoint({1, 0.5F});
    parent->addChild(label, 5);
    return label;
}

cocos2d::DrawNode* Panel(cocos2d::Node* parent, float x, float y, float width, float height,
                         cocos2d::Color4F fill, cocos2d::Color4F border) {
    cocos2d::DrawNode* drawing = cocos2d::DrawNode::create();
    const cocos2d::Vec2 corners[]{{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}};
    drawing->drawSolidPoly(corners, 4, fill);
    if (border.a > 0) drawing->drawPoly(corners, 4, true, border);
    parent->addChild(drawing);
    return drawing;
}

Button* Button::Create(const std::string& text, const cocos2d::Vec2& position,
                        const cocos2d::Size& size, std::function<void()> callback,
                        cocos2d::Color3B color, int priority) {
    Button* button = new (std::nothrow) Button();
    if (button && button->Init(text, position, size, std::move(callback), color, priority)) {
        button->autorelease();
        return button;
    }
    delete button;
    return nullptr;
}

bool Button::Init(const std::string& text, const cocos2d::Vec2& position, const cocos2d::Size& size,
                  std::function<void()> callback, cocos2d::Color3B color, int priority) {
    if (!LayerColor::initWithColor(cocos2d::Color4B(color), size.width, size.height)) return false;
    setContentSize(size);
    setPosition(position);
    setAnchorPoint({0, 0});
    callback_ = std::move(callback);
    label_ = Text(this, text, size.width / 2, size.height / 2, std::min(26.0F, size.height * 0.40F),
                      cocos2d::Color3B::WHITE);
    cocos2d::EventListenerTouchOneByOne* listener = cocos2d::EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](cocos2d::Touch* touch, cocos2d::Event*) {
        if (!getBoundingBox().containsPoint(touch->getLocation())) return false;
        pressed_ = true;
        setOpacity(190);
        return true;
    };
    listener->onTouchEnded = [this](cocos2d::Touch* touch, cocos2d::Event*) {
        setOpacity(255);
        if (!pressed_) return;
        pressed_ = false;
        if (getBoundingBox().containsPoint(touch->getLocation()) && callback_) callback_();
    };
    listener->onTouchCancelled = [this](cocos2d::Touch*, cocos2d::Event*) {
        pressed_ = false;
        setOpacity(255);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    setLocalZOrder(priority);
    return true;
}

void Button::SetText(const std::string& text) { label_->setString(text); }

void AddModalShield(cocos2d::Node* parent, const cocos2d::Color4B& color) {
    cocos2d::LayerColor* shield = cocos2d::LayerColor::create(color, 1280, 720);
    shield->setPosition({0, 0});
    parent->addChild(shield, 15);
    cocos2d::EventListenerTouchOneByOne* listener = cocos2d::EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    parent->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, shield);
}

std::string DescribeItem(const Item* item) {
    if (item == nullptr) return "空手";
    if (item->kind == ItemKind::Plate) return RecipeBook::PlateDescription(*item);
    std::string text = IngredientName(item->ingredient);
    text += item->chopped ? "（已切）" : "（未切）";
    if (item->heat != HeatState::Raw) text += HeatName(item->heat);
    return text;
}

std::string StationHint(StationType type) {
    switch (type) {
        case StationType::CuttingBoard: return "切菜中";
        case StationType::Stove: return "加热中";
        case StationType::Serving: return "交餐";
        case StationType::Assembly: return "合并";
        case StationType::Trash: return "丢弃";
        default: return "取出";
    }
}

bool IsValidIpv4(const std::string& host) {
    int a = -1, b = -1, c = -1, d = -1;
    char extra = '\0';
    if (std::sscanf(host.c_str(), "%d.%d.%d.%d%c", &a, &b, &c, &d, &extra) != 4) return false;
    return a >= 0 && a <= 255 && b >= 0 && b <= 255 && c >= 0 && c <= 255 &&
           d >= 0 && d <= 255 && !(a == 0 && b == 0 && c == 0 && d == 0);
}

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
#endif
    callback("手机设置 > WLAN 中查看 IP");
}

}  // namespace kitchen::ui
