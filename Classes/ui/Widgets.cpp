#include "Widgets.h"

#include <algorithm>
#include <cstdio>
#include <map>
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
#include <iphlpapi.h>
#endif

#include "core/Recipe.h"
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
#include <jni.h>
#include "platform/android/jni/JniHelper.h"
#endif

namespace kitchen::ui {

cocos2d::Label* Text(cocos2d::Node* parent, const std::string& text, float x, float y,
                     float size, cocos2d::Color3B color, cocos2d::TextHAlignment alignment) {
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    constexpr auto font = "Microsoft YaHei";
#else
    constexpr auto font = "sans-serif";
#endif
    auto* label = cocos2d::Label::createWithSystemFont(text, font, size);
    label->setPosition({x, y});
    label->setTextColor(cocos2d::Color4B(color));
    label->setAlignment(alignment, cocos2d::TextVAlignment::CENTER);
    if (alignment == cocos2d::TextHAlignment::LEFT) label->setAnchorPoint({0, 0.5F});
    if (alignment == cocos2d::TextHAlignment::RIGHT) label->setAnchorPoint({1, 0.5F});
    parent->addChild(label, 5);
    return label;
}

cocos2d::Label* TextBlock(cocos2d::Node* parent, const std::string& text, float x, float top_y,
                          float width, float size, cocos2d::Color3B color, float line_height) {
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    constexpr auto font = "Microsoft YaHei";
#else
    constexpr auto font = "sans-serif";
#endif
    auto* label = cocos2d::Label::createWithSystemFont(text, font, size);
    label->setTextColor(cocos2d::Color4B(color));
    label->setAnchorPoint({0, 1});
    label->setPosition({x, top_y});
    label->setHorizontalAlignment(cocos2d::TextHAlignment::LEFT);
    label->setVerticalAlignment(cocos2d::TextVAlignment::TOP);
    label->setDimensions(width, 560);
    if (line_height > 0) label->setLineHeight(line_height);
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
    // 0.44 keeps the smallest buttons (30 px card CTAs) at ~13 px instead of 12,
    // which is the floor for comfortable CJK reading at 1280x720.
    label_ = Text(this, text, size.width / 2, size.height / 2,
                  std::clamp(size.height * 0.44F, 13.0F, 26.0F), cocos2d::Color3B::WHITE);
    cocos2d::EventListenerTouchOneByOne* listener = cocos2d::EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](cocos2d::Touch* touch, cocos2d::Event*) {
        for (auto* node = static_cast<cocos2d::Node*>(this); node; node = node->getParent()) {
            if (!node->isVisible()) return false;
        }
        if (!cocos2d::Rect(cocos2d::Vec2::ZERO, getContentSize()).containsPoint(
                convertToNodeSpace(touch->getLocation()))) return false;
        pressed_ = true;
        setOpacity(190);
        return true;
    };
    listener->onTouchEnded = [this](cocos2d::Touch* touch, cocos2d::Event*) {
        setOpacity(255);
        if (!pressed_) return;
        pressed_ = false;
        if (isVisible() && cocos2d::Rect(cocos2d::Vec2::ZERO, getContentSize()).containsPoint(
                convertToNodeSpace(touch->getLocation())) && callback_) {
            auto invoke = callback_;
            invoke();
        }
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

void Button::SetColor(const cocos2d::Color3B& color) {
    setColor(color);
    setOpacity(255);
}

void AddModalShield(cocos2d::Node* parent, const cocos2d::Color4B& color) {
    cocos2d::LayerColor* shield = cocos2d::LayerColor::create(color, 1280, 720);
    shield->setPosition({0, 0});
    parent->addChild(shield, -1);
    cocos2d::EventListenerTouchOneByOne* listener = cocos2d::EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    parent->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, shield);
}

std::string DescribeItem(const Item* item) {
    if (item == nullptr) return "空手";
    if (item->kind == ItemKind::Plate) return RecipeBook::PlateDescription(*item);
    if (item->ingredient == Ingredient::Soybean && item->heat == HeatState::Cooked) return "豆浆";
    std::string text = IngredientName(item->ingredient);
    if (item->ingredient == Ingredient::PorkChop) {
        text += item->chopped ? "（已腌）" : "（未腌）";
    } else if (IngredientNeedsPrep(item->ingredient)) {
        text += item->chopped ? "（已切）" : "（未切）";
    }
    if (item->heat == HeatState::Cooked) text += " · 熟";
    else if (item->heat == HeatState::Burnt) text += " · 焦";
    return text;
}

std::string StationHint(StationType type) {
    switch (type) {
        case StationType::CuttingBoard: return "切菜中";
        case StationType::Marinate: return "腌制中";
        case StationType::Stove: return "加热中";
        case StationType::Fryer: return "煎炸中";
        case StationType::Braiser: return "炖煮中";
        case StationType::Steamer: return "蒸制中";
        case StationType::NoodlePot: return "煮面中";
        case StationType::SoyMilkMachine: return "磨浆中";
        case StationType::Serving: return "交餐";
        case StationType::Assembly: return "合并";
        case StationType::Trash: return "丢弃";
        default: return "取出";
    }
}

namespace {
// Reconnection still works within this process if UserDefault cannot create its XML file.
std::map<std::string, std::string> session_settings;
}  // namespace
std::string ReadSetting(const char* key, const std::string& fallback) {
    const auto cached = session_settings.find(key);
    if (cached != session_settings.end()) return cached->second;
    auto* settings = cocos2d::UserDefault::getInstance();
    return settings ? settings->getStringForKey(key, fallback) : fallback;
}

void SaveSetting(const char* key, const std::string& value) {
    session_settings[key] = value;
    if (auto* settings = cocos2d::UserDefault::getInstance()) settings->setStringForKey(key, value);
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
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    ULONG bytes = 0;
    if (GetAdaptersInfo(nullptr, &bytes) == ERROR_BUFFER_OVERFLOW) {
        std::vector<IP_ADAPTER_INFO> adapters((bytes + sizeof(IP_ADAPTER_INFO) - 1) / sizeof(IP_ADAPTER_INFO));
        if (GetAdaptersInfo(adapters.data(), &bytes) == ERROR_SUCCESS) {
            for (auto* adapter = adapters.data(); adapter; adapter = adapter->Next) {
                const std::string address = adapter->IpAddressList.IpAddress.String;
                if (IsValidIpv4(address) && IsValidIpv4(adapter->GatewayList.IpAddress.String)) {
                    callback(address);
                    return;
                }
            }
        }
    }
    callback("请用 ipconfig 查 IPv4");
#else
    callback("手机设置 > WLAN 中查看 IP");
#endif
}

}  // namespace kitchen::ui
