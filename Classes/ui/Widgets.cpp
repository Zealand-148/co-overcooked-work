#include "ui/Widgets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <new>
#include <utility>

#include "core/Recipe.h"
#include "ui/GameAudio.h"

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
#include <jni.h>

#include "platform/android/jni/JniHelper.h"
#endif
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
// Shell API 的声明依赖 Windows 基本类型，两个头文件须按此顺序引入。
#include <windows.h>

#include <shellapi.h>
#endif

namespace kitchen::ui {

using cocos2d::Color4B;
using cocos2d::Color4F;
using cocos2d::DrawNode;
using cocos2d::Event;
using cocos2d::EventCustom;
using cocos2d::EventListenerCustom;
using cocos2d::EventListenerKeyboard;
using cocos2d::EventListenerTouchOneByOne;
using cocos2d::FadeIn;
using cocos2d::FadeOut;
using cocos2d::Label;
using cocos2d::LayerColor;
using cocos2d::Node;
using cocos2d::RepeatForever;
using cocos2d::Sequence;
using cocos2d::Size;
using cocos2d::Sprite;
using cocos2d::TextHAlignment;
using cocos2d::Touch;

Art RecipeIcon(RecipeId id) { return static_cast<Art>(id); }

Art ItemIcon(const Item& item) {
  using A = Art;
  if (item.kind == ItemKind::Plate) {
    for (const auto& r : RecipeBook::All()) {
      if (RecipeBook::Matches(item, r.id)) {
        return RecipeIcon(r.id);
      }
    }
    return A::Plates;
  }
  static constexpr A kIngredientArt[]{
      A::Pork,      A::Greens,    A::Dough,       A::Tea,         A::Tomato,
      A::Egg,       A::Rice,      A::Wing,        A::Ribs,        A::Mince,
      A::Pork,      A::Greens,    A::Dough,       A::Tomato,      A::Wing,
      A::Ribs,      A::BeatenEgg, A::Mince,       A::Dough,       A::Blanched,
      A::Wing,      A::Ribs,      A::BeatenEgg,   A::Chop,        A::Oil,
      A::TomatoEgg, A::Nanchang,  A::RicePortion, A::SeaweedWing, A::GlazedRibs,
      A::SoyEgg,    A::MilkTea,   A::Bread,       A::Bin};
  static_assert(sizeof(kIngredientArt) / sizeof(*kIngredientArt) ==
                std::size_t(Ingredient::None));
  return item.ingredient == Ingredient::None
             ? A::Plates
             : kIngredientArt[std::size_t(item.ingredient)];
}

Art StationIcon(StationType type) {
  const auto supply = Supply(type);
  if (supply != Ingredient::None) {
    return ItemIcon(Item::Food(supply));
  }
  using T = StationType;
  switch (type) {
    case T::CuttingBoard:
      return Art::Board;
    case T::Mixer:
      return Art::Mixer;
    case T::Stove:
      return Art::Stove;
    case T::Soup:
      return Art::Soup;
    case T::Wok:
      return Art::Wok;
    case T::RiceCooker:
      return Art::Cooker;
    case T::Fryer:
      return Art::Fryer;
    case T::Glaze:
      return Art::Glaze;
    case T::Steamer:
      return Art::Steamer;
    case T::Seasoning:
      return Art::Seasoning;
    case T::Oven:
      return Art::Oven;
    case T::Brewer:
      return Art::Brewer;
    case T::Customer:
      return Art::Register;
    case T::Trash:
      return Art::Bin;
    case T::Serving:
      return Art::Bell;
    default:
      return Art::Plates;
  }
}

// 图标和校徽的尺寸均为二次幂。给缓存中的纹理生成一次缩小层级，
// 防止细线在订单小图、角色移动和缩放时闪烁。两张非二次幂版画不使用本函数。
void SmoothIcon(Sprite* sprite) {
  auto* texture = sprite->getTexture();
  if (texture->hasMipmaps()) {
    return;
  }
  texture->generateMipmap();
  using cocos2d::backend::SamplerAddressMode;
  using cocos2d::backend::SamplerFilter;
  texture->setTexParameters(
      {SamplerFilter::LINEAR, SamplerFilter::LINEAR_MIPMAP_LINEAR,
       SamplerAddressMode::CLAMP_TO_EDGE, SamplerAddressMode::CLAMP_TO_EDGE});
}

Sprite* Icon(Node* parent, Art art, float x, float y, float size, int z) {
  const bool flower = art >= Art::Blossom;
  const bool device = art >= Art::Board;
  const int index = flower ? (art == Art::Blossom ? 13 : 14)
                           : static_cast<int>(art) -
                                 (device ? static_cast<int>(Art::Board) : 0);
  const int cols = device ? 4 : 5;
  const float cell = (flower ? 1024.f : 1254.f) / cols;
  cocos2d::Rect tile((index % cols) * cell, (index / cols) * cell, cell, cell);
  // 菜品原图各行的透明沟槽略有偏移，逐行取边界以免混进相邻图案。
  if (!device) {
    static constexpr int kRowEdges[][6] = {{0, 268, 508, 759, 1023, 1254},
                                           {0, 251, 521, 742, 998, 1254},
                                           {0, 265, 510, 751, 1000, 1254},
                                           {0, 263, 500, 755, 985, 1254},
                                           {0, 258, 500, 747, 1008, 1254}};
    const auto& row = kRowEdges[index / cols];
    const int col = index % cols;
    tile.origin.x = float(row[col]);
    tile.size.width = float(row[col + 1] - row[col]);
  }
  auto* sprite = Sprite::create(flower   ? "canteen.png"
                                : device ? "devices.png"
                                         : "dishes.png",
                                tile);
  if (flower) {
    SmoothIcon(sprite);
  }
  sprite->setPosition({x, y});
  sprite->setScale(size / std::max(tile.size.width, tile.size.height));
  parent->addChild(sprite, z);
  return sprite;
}

// 版画与游戏底色分开，关卡内不重复铺放封面文字。
void Poster(Node* parent, LevelId level) {
  auto* picture = Sprite::create(
      level == LevelId::SunnyKitchen ? "siping.png" : "jiading.png");
  picture->setScale(720.f / picture->getContentSize().width);
  picture->setPosition({360, 360});
  parent->addChild(picture, -5);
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
  if (alignment == TextHAlignment::LEFT) {
    label->setAnchorPoint({0, 0.5F});
  }
  if (alignment == TextHAlignment::RIGHT) {
    label->setAnchorPoint({1, 0.5F});
  }
  parent->addChild(label, 5);
  return label;
}

// 长错误信息与不同平台的字宽均可能超出可用空间。每次从未缩放宽度重新计算。
void FitText(Label* label, float width) {
  label->setScale(
      std::min(1.f, width / std::max(1.f, label->getContentSize().width)));
}

void RoundRect(DrawNode* pen, float x, float y, float w, float h, float radius,
               Color4F fill) {
  if (w <= 0 || h <= 0) {
    return;
  }
  const float r = std::min({radius, w / 2, h / 2});
  if (r <= 0) {
    pen->drawSolidRect({x, y}, {x + w, y + h}, fill);
    return;
  }
  // 用一个凸多边形绘制圆角，避免半透明矩形拼接处重复着色。
  const Vec2 centers[]{{x + w - r, y + h - r},
                       {x + r, y + h - r},
                       {x + r, y + r},
                       {x + w - r, y + r}};
  std::array<Vec2, 28> points;
  std::size_t n = 0;
  for (int corner = 0; corner < 4; ++corner) {
    for (int i = 0; i <= 6; ++i) {
      const float a = (corner * 6 + i) * 3.14159265F / 12;
      points[n++] = centers[corner] + Vec2(std::cos(a), std::sin(a)) * r;
    }
  }
  pen->drawSolidPoly(points.data(), static_cast<int>(n), fill);
}

DrawNode* Panel(Node* parent, float x, float y, float w, float h, Color fill,
                float radius, int z) {
  auto* pen = DrawNode::create();
  RoundRect(pen, x, y, w, h, radius, Color4F(fill));
  parent->addChild(pen, z);
  return pen;
}

void Ticket(Node* parent, float x, float y, float w, float h) {
  auto* pen = DrawNode::create();
  parent->addChild(pen, -1);
  RoundRect(pen, x + 3, y - 8, w, h, 30, Color4F(0.04F, 0.15F, 0.22F, 0.32F));
  RoundRect(pen, x - 2, y - 2, w + 4, h + 4, 31, Color4F(theme::kInk));
  RoundRect(pen, x, y, w, h, 30, Color4F(theme::kPaper));
}

Button* Button::Create(const std::string& text, const Vec2& position,
                       const Size& size, std::function<void()> callback,
                       Color color) {
  auto* button = new (std::nothrow) Button();
  if (button &&
      button->Init(text, position, size, std::move(callback), color)) {
    button->autorelease();
    return button;
  }
  delete button;
  return nullptr;
}

bool Button::Hit(Touch* touch) const {
  // getBoundingBox() 属于父节点空间，直接拿世界坐标比较会使子菜单错位。
  for (const Node* p = this; p; p = p->getParent()) {
    if (!p->isVisible()) {
      return false;
    }
  }
  return cocos2d::Rect(Vec2::ZERO, getContentSize())
      .containsPoint(convertToNodeSpace(touch->getLocation()));
}

bool Button::Init(const std::string& text, const Vec2& position,
                  const Size& size, std::function<void()> callback,
                  Color color) {
  if (!LayerColor::initWithColor(Color4B(0, 0, 0, 0), size.width,
                                 size.height)) {
    return false;
  }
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
    if (finger_ >= 0 || !Hit(touch)) {
      return false;
    }
    finger_ = touch->getID();
    face_->setPositionY(-3);
    label_->setPositionY(getContentSize().height / 2 - 2);
    return true;
  };
  listener->onTouchEnded = [this](Touch* touch, Event*) {
    if (touch->getID() != finger_) {
      return;
    }
    CancelPress();
    // 回调可能关闭弹窗并释放本按钮。拷贝后执行，回调之后不再访问 this。
    if (Hit(touch) && callback_) {
      GameAudio::PlayUiClick();
      auto invoke = callback_;
      invoke();
    }
  };
  listener->onTouchCancelled = [this](Touch* touch, Event*) {
    if (touch->getID() == finger_) {
      CancelPress();
    }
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
  if (label_->getString() == text) {
    return;
  }
  label_->setString(text);
  FitText(label_, getContentSize().width - 16);
}

void Button::SetFill(Color color) {
  if (fill_ == color) {
    return;
  }
  fill_ = color;
  face_->clear();
  const Size size = getContentSize();
  RoundRect(face_, 0, -4, size.width, size.height, 16, Color4F(theme::kInk));
  RoundRect(face_, 0, 0, size.width, size.height, 16, Color4F(color));
}

// 监听器随弹窗按钮销毁，按 M 和点按开关会同步更新当前可见文字。
void AddMusicSwitch(Node* parent, const Vec2& position, const Size& size) {
  const auto caption = [] {
    return GameAudio::MusicEnabled() ? "音乐：开" : "音乐：关";
  };
  auto* toggle = Button::Create(caption(), position, size,
                                GameAudio::ToggleMusic, theme::kInk);
  parent->addChild(toggle);
  auto* listener = EventListenerCustom::create(
      GameAudio::kMusicChanged,
      [toggle, caption](EventCustom*) { toggle->SetText(caption()); });
  toggle->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                       toggle);
}

void AddModalShield(Node* parent) {
  // 整个弹窗处于场景上方，遮罩在弹窗最底层，既拦截穿透点击又不遮正文。
  auto* shield = LayerColor::create(Color4B(7, 30, 51, 184), 1280, 720);
  parent->addChild(shield, -10);
  auto* listener = EventListenerTouchOneByOne::create();
  listener->setSwallowTouches(true);
  // Cocos 的触摸派发不会自动跳过不可见节点，隐藏连接面板时必须主动放行。
  listener->onTouchBegan = [parent](Touch*, Event*) {
    return parent->isVisible();
  };
  parent->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                       shield);
}

std::string DescribeItem(const Item* item) {
  if (!item) {
    return "空手";
  }
  if (item->kind == ItemKind::Plate) {
    return RecipeBook::PlateDescription(*item);
  }
  return IngredientName(item->ingredient);
}

// 逐位限制长度，拒绝正负号、空白、端口和不完整的地址。
bool IsValidIpv4(const std::string& host) {
  int parts = 1, digits = 0, value = 0;
  bool nonzero = false;
  for (char c : host) {
    if (c == '.') {
      if (digits == 0 || ++parts > 4) {
        return false;
      }
      digits = value = 0;
    } else {
      if (c < '0' || c > '9' || ++digits > 3 || (digits > 1 && value == 0)) {
        return false;
      }
      value = value * 10 + c - '0';
      if (value > 255) {
        return false;
      }
      nonzero |= value != 0;
    }
  }
  return parts == 4 && digits > 0 && nonzero;
}

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
bool HostAddressField::init() {
  if (!Node::init()) {
    return false;
  }
  setContentSize({536, 76});
  setAnchorPoint({.5f, .5f});
  border_ = Panel(this, -3, -3, 542, 82, theme::kBlue, 14, -1);
  Panel(this, 0, 0, 536, 76, theme::kMist);
  selection_ = DrawNode::create();
  addChild(selection_, 1);
  // 等宽数字和句点使点击定位与插入光标在全屏缩放后仍能对齐。
  text_ = Label::createWithSystemFont("0000000000", "Consolas", 30);
  advance_ = std::max(1.f, text_->getContentSize().width / 10.f);
  text_->setAnchorPoint({0, .5f});
  text_->setPosition(22, 38);
  addChild(text_, 2);
  hint_ = Text(this, "", 514, 38, 16, theme::kSlate, TextHAlignment::RIGHT);
  caret_ = Panel(this, 0, 0, 2, 34, theme::kBlue, 0, 3);
  caret_->runAction(RepeatForever::create(
      Sequence::create(FadeOut::create(.55f), FadeIn::create(.45f), nullptr)));

  auto* tap = EventListenerTouchOneByOne::create();
  tap->setSwallowTouches(true);
  tap->onTouchBegan = [this](Touch* touch, Event*) {
    const Vec2 p = convertToNodeSpace(touch->getLocation());
    focused_ = cocos2d::Rect(Vec2::ZERO, getContentSize()).containsPoint(p);
    selected_ = false;
    if (focused_) {
      const float index = std::round((p.x - 22) / advance_);
      cursor_ = static_cast<std::size_t>(
          std::clamp(index, 0.f, static_cast<float>(value_.size())));
    }
    Refresh();
    return focused_;
  };
  _eventDispatcher->addEventListenerWithSceneGraphPriority(tap, this);
  auto* keyboard = EventListenerKeyboard::create();
  keyboard->onKeyPressed = [this](Key key, Event*) {
    if (key == Key::KEY_LEFT_CTRL || key == Key::KEY_RIGHT_CTRL) {
      ctrl_ = true;
    } else if (focused_) {
      OnKey(key);
    }
  };
  keyboard->onKeyReleased = [this](Key key, Event*) {
    if (key == Key::KEY_LEFT_CTRL || key == Key::KEY_RIGHT_CTRL) {
      ctrl_ = false;
    }
  };
  _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
  Refresh();
  return true;
}

void HostAddressField::setText(const std::string& value) {
  value_ = IsValidIpv4(value) ? value : "";
  cursor_ = value_.size();
  selected_ = false;
  Refresh();
}

void HostAddressField::OnKey(Key key) {
  if (ctrl_) {
    if (key == Key::KEY_A || key == Key::KEY_CAPITAL_A) {
      selected_ = !value_.empty();
    } else if (key == Key::KEY_V || key == Key::KEY_CAPITAL_V) {
      // 只有主动粘贴时读取剪贴板。无效内容不替换已填的地址。
      const char* pasted = glfwGetClipboardString(glfwGetCurrentContext());
      if (pasted && IsValidIpv4(pasted)) {
        setText(pasted);
      } else {
        hint_->setString("请粘贴完整 IPv4");
      }
      return;
    } else {
      return;
    }
  } else if (key == Key::KEY_ESCAPE || key == Key::KEY_ENTER ||
             key == Key::KEY_KP_ENTER) {
    focused_ = selected_ = false;
  } else if (key == Key::KEY_LEFT_ARROW || key == Key::KEY_HOME) {
    cursor_ =
        selected_ || key == Key::KEY_HOME || cursor_ == 0 ? 0 : cursor_ - 1;
    selected_ = false;
  } else if (key == Key::KEY_RIGHT_ARROW || key == Key::KEY_END) {
    cursor_ = selected_ || key == Key::KEY_END
                  ? value_.size()
                  : std::min(cursor_ + 1, value_.size());
    selected_ = false;
  } else {
    const bool digit = key >= Key::KEY_0 && key <= Key::KEY_9;
    if (!digit && key != Key::KEY_PERIOD && key != Key::KEY_BACKSPACE &&
        key != Key::KEY_DELETE) {
      return;
    }
    if (selected_) {
      value_.clear();
      cursor_ = 0;
      selected_ = false;
    }
    if (key == Key::KEY_BACKSPACE) {
      if (cursor_) {
        value_.erase(--cursor_, 1);
      }
    } else if (key == Key::KEY_DELETE) {
      value_.erase(cursor_, 1);
    } else if (value_.size() < 15) {
      const char c = digit ? static_cast<char>('0' + static_cast<int>(key) -
                                               static_cast<int>(Key::KEY_0))
                           : '.';
      value_.insert(cursor_++, 1, c);
    }
  }
  Refresh();
}

void HostAddressField::Refresh() {
  const bool placeholder = !focused_ && value_.empty();
  text_->setString(placeholder ? "192.168.1.20" : value_);
  text_->setTextColor(Color4B(placeholder ? theme::kSlate : theme::kInk));
  hint_->setString(focused_ ? "Ctrl+V 粘贴" : "点击编辑");
  border_->setVisible(focused_);
  selection_->clear();
  if (selected_) {
    RoundRect(selection_, 20, 19, value_.size() * advance_ + 4, 38, 4,
              Color4F(theme::kGold));
  }
  caret_->setPosition(22 + cursor_ * advance_, 21);
  caret_->setVisible(focused_ && !selected_);
}

// Windows 专有网络 API 隔离在桌面入口，避免平台头文件进入跨平台 UI。
std::string DesktopIpv4();
#endif

// 只有房主主动点击并同意 UAC，才为当前程序添加本地子网入站规则。
bool AllowLanFirewall() {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
  wchar_t system_directory[MAX_PATH]{};
  const auto length = GetSystemDirectoryW(system_directory, MAX_PATH);
  if (!length || length >= MAX_PATH) {
    return false;
  }
  wchar_t program[32768]{};
  const auto size = GetModuleFileNameW(nullptr, program, 32768);
  if (!size || size >= 32768) {
    return false;
  }
  const std::wstring netsh = std::wstring(system_directory) + L"\\netsh.exe";
  const std::wstring parameters =
      L"advfirewall firewall add rule name=\"StoveSquad LAN 47077\" "
      L"dir=in action=allow protocol=TCP localport=" +
      std::to_wstring(kDefaultPort) +
      L" remoteip=LocalSubnet profile=any program=\"" + program + L"\"";
  SHELLEXECUTEINFOW info{};
  info.cbSize = sizeof(info);
  info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
  info.lpVerb = L"runas";
  info.lpFile = netsh.c_str();
  info.lpParameters = parameters.c_str();
  info.nShow = SW_HIDE;
  if (!ShellExecuteExW(&info)) {
    return false;
  }
  if (info.hProcess == nullptr) {
    return false;
  }
  const DWORD waited = WaitForSingleObject(info.hProcess, 15000);
  DWORD exit_code = 1;
  if (waited == WAIT_OBJECT_0) {
    GetExitCodeProcess(info.hProcess, &exit_code);
  }
  CloseHandle(info.hProcess);
  return waited == WAIT_OBJECT_0 && exit_code == 0;
#else
  return false;
#endif
}

void ShowLocalIpv4(std::function<void(const std::string&)> callback) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
  cocos2d::JniMethodInfo method;
  if (cocos2d::JniHelper::getStaticMethodInfo(
          method, "org/cocos2dx/cpp/AppActivity", "getLocalIpAddress",
          "()Ljava/lang/String;")) {
    auto java_string = static_cast<jstring>(
        method.env->CallStaticObjectMethod(method.classID, method.methodID));
    if (java_string != nullptr) {
      const char* chars = method.env->GetStringUTFChars(java_string, nullptr);
      const std::string result = chars == nullptr ? "无法获取" : chars;
      if (chars != nullptr) {
        method.env->ReleaseStringUTFChars(java_string, chars);
      }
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
