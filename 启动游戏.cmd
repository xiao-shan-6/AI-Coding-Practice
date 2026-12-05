@echo off
chcp 65001 >nul
setlocal

set "GAME=%~dp0dist\YiJing-Chess-win32-x64\YiJing-Chess.exe"
if exist "%GAME%" (
    start "" "%GAME%"
    exit /b 0
)

echo 找不到已打包的游戏程序。
echo 请先运行：npm run package:win
pause
exit /b 1
