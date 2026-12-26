#pragma once

#include "cocos2d.h"

namespace kitchen::ui {

// 同济主题配色：同济蓝 + 樱花粉 + 米白。
// 菜单、对局 HUD 与程序化厨房美术共用这一套色板，避免各处硬编码漂移。
inline const cocos2d::Color3B kBlue(0, 86, 150);
inline const cocos2d::Color3B kBlueDeep(10, 48, 88);
inline const cocos2d::Color3B kNight(14, 34, 64);
inline const cocos2d::Color3B kBlueSoft(58, 128, 184);
inline const cocos2d::Color3B kBluePale(190, 214, 236);
inline const cocos2d::Color3B kSakura(236, 150, 178);
inline const cocos2d::Color3B kSakuraDeep(206, 104, 140);
inline const cocos2d::Color3B kSakuraLight(255, 224, 234);
inline const cocos2d::Color3B kCream(255, 247, 235);
inline const cocos2d::Color3B kPaper(255, 252, 247);
inline const cocos2d::Color3B kInk(28, 42, 62);
inline const cocos2d::Color3B kMuted(98, 108, 124);
inline const cocos2d::Color3B kGold(255, 202, 94);
inline const cocos2d::Color3B kCoral(205, 84, 62);
inline const cocos2d::Color3B kTeal(0, 122, 130);
inline const cocos2d::Color3B kSlate(108, 118, 132);

inline cocos2d::Color4F Rgba(const cocos2d::Color3B& color, float alpha = 1.0F) {
    return cocos2d::Color4F(color.r / 255.0F, color.g / 255.0F, color.b / 255.0F, alpha);
}

inline constexpr const char* kDisclaimer = "非官方课程作品 · 仅供课程展示";

}  // namespace kitchen::ui
