#include "AppDelegate.h"

#include <iphlpapi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace kitchen::ui {

// 大厅只展示本机 IPv4。按 Windows 返回的大小分配缓冲区，网卡链表的指针仅在此函数内有效。
std::string DesktopIpv4() {
  constexpr auto fallback = "请查看系统网络设置";
  ULONG bytes = 0;
  if (GetAdaptersInfo(nullptr, &bytes) != ERROR_BUFFER_OVERFLOW || bytes == 0) {
    return fallback;
  }
  std::vector<IP_ADAPTER_INFO> buffer((bytes + sizeof(IP_ADAPTER_INFO) - 1) /
                                      sizeof(IP_ADAPTER_INFO));
  if (GetAdaptersInfo(buffer.data(), &bytes) != NO_ERROR) {
    return fallback;
  }

  // 多网卡时优先选有网关的无线网卡，其次选有线网卡，减少虚拟网卡地址干扰。
  // 优先显示常规局域网地址，忽略临时的链路本地地址。
  const auto is_link_local = [](const std::string& ip) {
    return ip.rfind("169.254.", 0) == 0;
  };
  const auto is_virtual = [](const IP_ADAPTER_INFO* adapter) {
    std::string text = adapter->Description;
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });
    static const char* keywords[] = {
        "virtual",   "hyper-v",   "wsl",      "vmware",    "virtualbox",
        "tap-",      "tunnel",    "loopback", "bluetooth", "zerotier",
        "tailscale", "wireguard", "vpn",      "npcap",     "array networks"};
    for (const char* keyword : keywords) {
      if (text.find(keyword) != std::string::npos) {
        return true;
      }
    }
    return false;
  };
  std::string address = fallback;
  int best = -1;
  for (auto* adapter = buffer.data(); adapter; adapter = adapter->Next) {
    const std::string ip = adapter->IpAddressList.IpAddress.String;
    if (ip.empty() || ip == "0.0.0.0" || ip.rfind("127.", 0) == 0 ||
        is_link_local(ip)) {
      continue;
    }
    const std::string gateway = adapter->GatewayList.IpAddress.String;
    const bool has_gateway = !gateway.empty() && gateway != "0.0.0.0";
    unsigned a = 0, b = 0;
    const bool private_ip =
        std::sscanf(ip.c_str(), "%u.%u", &a, &b) == 2 &&
        (a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31));
    const int score = (has_gateway ? 8 : 0) + (is_virtual(adapter) ? -8 : 4) +
                      (adapter->Type == IF_TYPE_IEEE80211      ? 4
                       : adapter->Type == MIB_IF_TYPE_ETHERNET ? 2
                                                               : 0) +
                      (private_ip ? 2 : 0);
    if (score > best) {
      address = ip;
      best = score;
    }
  }
  return address;
}

}  // namespace kitchen::ui

// Windows 只负责启动、显示比例和本地存档目录，场景及规则与 Android 共用。
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  SetProcessDPIAware();
  // AppDelegate 在消息循环整个生命周期内有效，退出后由栈自动析构。
  AppDelegate application;

  // 使用可执行文件旁的 Save 目录，让从不同工作目录启动的同一份游戏读到同一份记录。
  auto* files = cocos2d::FileUtils::getInstance();
  const auto resources =
      std::filesystem::u8path(files->getDefaultResourceRootPath());
  const auto save = (resources / ".." / "Save").lexically_normal();
  std::error_code error;
  std::filesystem::create_directories(save, error);
  if (!error) {
    files->setWritablePath(save.generic_u8string() + "/");
  }

#ifdef STOVE_SCENE_TESTS
  extern int RunSceneTests(AppDelegate & app);
  return RunSceneTests(application);
#else
  return cocos2d::Application::getInstance()->run();
#endif
}
