@echo off
setlocal
chcp 65001 >nul
title StoveSquad LAN firewall
if not exist "%~dp0StoveSquad.exe" (
  echo 请在解压后的 Windows 游戏目录中使用本脚本。
  pause
  exit /b 1
)
"%SystemRoot%\System32\netsh.exe" advfirewall firewall add rule name="StoveSquad LAN 47077" dir=in action=allow protocol=TCP localport=47077 remoteip=LocalSubnet profile=any program="%~dp0StoveSquad.exe"
if errorlevel 1 (
  echo 添加规则失败，请右键以管理员身份运行。
  pause
  exit /b 1
)
echo 仅为当前游戏放行本地子网入站 TCP 47077，请让伙伴重试加入。
pause
