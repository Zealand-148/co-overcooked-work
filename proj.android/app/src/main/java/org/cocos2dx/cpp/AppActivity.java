package org.cocos2dx.cpp;

import android.os.Build;
import android.os.Bundle;
import android.view.WindowManager;
import org.cocos2dx.lib.Cocos2dxActivity;

import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.NetworkInterface;
import java.util.Collections;

/** Android 平台入口。复用引擎的视图与生命周期，只处理窗口和局域网地址。 */
public class AppActivity extends Cocos2dxActivity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // 必须在父类创建渲染视图之前配置虚拟导航键。
        super.setEnableVirtualButton(false);
        super.onCreate(savedInstanceState);
        if (!isTaskRoot()) return;
        // Android 9 起允许横屏延伸到短边刘海区域，场景按设计分辨率等比缩放。
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams params = getWindow().getAttributes();
            params.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(params);
        }
    }

    /**
     * 房主大厅由 Widgets.cpp 的 ShowLocalIpv4 通过 JNI 调用此静态方法。
     * 地址只用于显示，真正的监听与连接由 C++ 的 LanTransport 负责。
     */
    public static String getLocalIpAddress() {
        String fallback = "未找到 Wi-Fi IPv4";
        try {
            for (NetworkInterface network : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!network.isUp() || network.isLoopback() || network.isVirtual()) continue;
                for (InetAddress address : Collections.list(network.getInetAddresses())) {
                    if (address.isLoopbackAddress() || !(address instanceof Inet4Address)) continue;
                    String ip = address.getHostAddress();
                    // 未取得 DHCP 的 169.254.x.x 不能作为局域网房主地址。
                    if (ip.startsWith("169.254.")) continue;
                    // 多网卡设备优先展示 Wi-Fi 或热点地址，其他 IPv4 仅作备选。
                    if (network.getName().startsWith("wlan") || network.getName().startsWith("ap") ||
                        network.getName().startsWith("swlan")) return ip;
                    fallback = ip;
                }
            }
        } catch (Exception ignored) {
            return "无法获取，请查看 WLAN 详情";
        }
        return fallback;
    }
}
