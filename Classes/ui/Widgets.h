#pragma once

#include <functional>
#include <string>

#include "cocos2d.h"
#include "net/Protocol.h"

namespace kitchen::ui {

// The UI layer draws with Cocos vectors; rule-layer vectors stay in namespace kitchen.
// This alias prevents unqualified Vec2 from accidentally resolving to kitchen::Vec2.
using Vec2 = cocos2d::Vec2;

cocos2d::Label* Text(cocos2d::Node* parent, const std::string& text, float x, float y,
                     float size = 24, cocos2d::Color3B color = cocos2d::Color3B(60, 47, 42),
                     cocos2d::TextHAlignment alignment = cocos2d::TextHAlignment::CENTER);
// Wrapped multi-line block anchored at its top-left corner.
cocos2d::Label* TextBlock(cocos2d::Node* parent, const std::string& text, float x, float top_y,
                          float width, float size, cocos2d::Color3B color, float line_height = 0);
cocos2d::DrawNode* Panel(cocos2d::Node* parent, float x, float y, float width, float height,
                         cocos2d::Color4F fill, cocos2d::Color4F border = cocos2d::Color4F(0, 0, 0, 0));

class Button : public cocos2d::LayerColor {
public:
    static Button* Create(const std::string& text, const cocos2d::Vec2& position,
                          const cocos2d::Size& size, std::function<void()> callback,
                          cocos2d::Color3B color = cocos2d::Color3B(196, 89, 58), int priority = 0);
    bool Init(const std::string& text, const cocos2d::Vec2& position, const cocos2d::Size& size,
              std::function<void()> callback, cocos2d::Color3B color, int priority);
    void SetText(const std::string& text);
    void SetColor(const cocos2d::Color3B& color);

private:
    cocos2d::Label* label_{nullptr};
    std::function<void()> callback_;
    bool pressed_{false};
};

void AddModalShield(cocos2d::Node* parent, const cocos2d::Color4B& color);
std::string DescribeItem(const Item* item);
std::string StationHint(StationType type);
std::string ReadSetting(const char* key, const std::string& fallback = "");
void SaveSetting(const char* key, const std::string& value);
bool IsValidIpv4(const std::string& host);
void ShowLocalIpv4(std::function<void(const std::string&)> callback);

}  // namespace kitchen::ui
