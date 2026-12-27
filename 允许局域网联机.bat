@echo off
chcp 65001 >nul
title StoveSquad LAN firewall
net session >nul 2>&1
if %errorlevel% neq 0 (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
netsh advfirewall firewall delete rule name="StoveSquad LAN 47077" >nul 2>&1
netsh advfirewall firewall add rule name="StoveSquad LAN 47077" dir=in action=allow protocol=TCP localport=47077 profile=any
if errorlevel 1 (
  echo.
  echo 添加防火墙规则失败，请确认当前账号有管理员权限。
) else (
  echo.
  echo 已放行入站 TCP 47077，所有网络配置生效。
  echo 请回到游戏，让伙伴重新点击“加入房间”。
)
echo.
pause
