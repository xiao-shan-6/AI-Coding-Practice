# 弈境国际象棋

一个以 C++17 棋规引擎为核心的桌面国际象棋应用。图形界面负责棋盘、
选子、合法落点高亮、棋谱和操作按钮；所有合法性与终局判定均通过
UCI 扩展接口交给经过 perft 验证的 C++ 引擎。

![首页](docs/screenshots/home.png)

![本地对战](docs/screenshots/game.png)

![将军提示](docs/screenshots/check-alert.png)

![音效设置](docs/screenshots/settings.png)

![联网对战](docs/screenshots/online-lobby.png)

## 桌面应用

当前版本包含：

- 首页选择“本地对战”或“联网对战”。
- 本地双人同屏对战。
- 当前回合、将军和终局状态提示。
- 被将军时显示提示素材，并在被将军的王所在格显示脉冲警示框。
- 选子、合法落点、可吃目标及上一步高亮。
- 投降、重新开始、悔棋、翻转棋盘和返回主菜单。
- 6 套棋盘主题，使用提供的完整素材包。
- 完整棋局音效：选子、落子、吃子、易位、升变、将军、将杀、
  和棋、认输和开局，并提供会记忆状态的音效开关。
- 联网创建房间、复制网址、粘贴网址加入和双方实时落子同步。
- 联网模式由开房方作为主机并执白，加入者执黑。
- 棋盘会根据己方颜色自动调整视角，自己的棋子始终位于下方。
- 联网投降实时同步；主机可重新开始，加入者使用同一棋局状态。

Windows x64 便携版位于：

```text
dist/YiJing-Chess-win32-x64/YiJing-Chess.exe
```

必须保留整个 `YiJing-Chess-win32-x64` 目录，因为其中包含 Electron
运行库、界面资源和内置 `chess.exe`。

### 打开游戏

最直接的方式是双击项目根目录中的快捷方式：

```text
弈境国际象棋.lnk
```

快捷方式是 Windows 原生 Unicode 文件，不经过命令提示符，因此不会
再出现批处理文件因系统代码页不同而产生的乱码。还可以进入
`dist/YiJing-Chess-win32-x64` 直接双击 `YiJing-Chess.exe`。

如果要把游戏发给其他电脑，请发送并解压
`artifacts/弈境国际象棋-Windows-x64.zip`，然后双击解压目录中的
`YiJing-Chess.exe`。不要只复制单独的 EXE。

从源码启动：

```powershell
npm install
npm start
```

重新编译引擎并打包：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
npm run package:win
```

界面和交互自动化测试：

```powershell
npm run test:ui
npm run test:online
```

## 联网对战

1. 主机打开“联网对战”，点击“创建并分享房间”。
2. 点击“复制网址”，将完整网址发送给对手。
3. 对手打开“联网对战”，粘贴网址并点击“连接房间”。
4. 连接成功后，主机执白先行，加入者执黑。

房间服务由主机应用提供。创建房间时，应用自动启动内置的
Cloudflare Quick Tunnel，生成类似
`https://随机名称.trycloudflare.com/room/...` 的公网网址。加入方通过
WSS 连接该地址，不需要路由器端口映射。

公网地址只在主机应用运行期间有效，关闭房间或退出应用后失效。Quick
Tunnel 不承诺生产级可用性；长期固定地址应使用命名 Cloudflare Tunnel
或自建公网中继服务器。

## C++ 引擎构建

### CMake（推荐）

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\build\chess.exe
```

Linux：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/chess
```

### MSVC

请在已初始化 MSVC 环境的 Developer PowerShell 中执行：

```powershell
cl /std:c++17 /EHsc /O2 /W4 /permissive- /utf-8 /Iinclude `
  src\board.cpp src\movegen.cpp src\eval.cpp src\search.cpp src\main.cpp `
  /Fe:chess.exe
```

### g++

```bash
g++ -O2 -std=c++17 -Wall -Wextra -Wpedantic \
  src/board.cpp src/movegen.cpp src/eval.cpp src/search.cpp src/main.cpp \
  -Iinclude -pthread -o chess
```

Windows 控制台若不能正确显示 Unicode 棋子，可先执行 `chcp 65001`，
或使用 `--ascii` 切换为 `KQRBNP` 字符。

## 终端与 UCI

```text
chess                         启动时选择双人或人机
chess --two-player            双人同机
chess --ai                    人机对战，玩家执白
chess --ai-black              人机对战，玩家执黑
chess --ascii --no-color      ASCII 棋子、无 ANSI 颜色
chess --uci                   纯 UCI 模式
chess --self-test             全部规则与 perft 自测
chess --perft 5               初局 perft，指定深度
chess --perft 3 "<FEN>"       指定局面的 perft
```

终端命令：

```text
new                 新局
undo [N]            悔棋；人机模式默认撤到玩家回合
flip                翻转视角
fen                 输出 FEN
save [game.txt]     保存
load [game.txt]     载入
mode two|ai         切换模式
side white|black    选择玩家执子颜色
draw                提议和棋
ai time 1000        每步思考 1000 毫秒
ai depth 4          固定搜索 4 层
ascii / unicode     切换显示字符
setfen <FEN>        从指定局面开始
moves               显示 SAN 棋谱
help                帮助
quit                退出
```

走法可输入 UCI 格式（`e2e4`、`e7e8q`）或 SAN
格式（`Nf3`、`O-O`、`exd5`）。只输入起始格（如 `e2`）时，
程序会高亮该棋子的全部合法落点，再输入目标格即可。

## 引擎实现摘要

- 六类棋子走法、阻挡和合法王安全检查。
- 王车易位、吃过路兵、四种升变。
- 将杀、逼和、双方同意和棋、三次重复、50 回合、75 回合和
  子力不足和棋。
- Zobrist 哈希、完整 FEN 解析和输出、UCI/SAN 双记谱。
- negamax、alpha-beta、迭代加深、静态搜索、MVV-LVA、killer、
  history、64 MiB 置换表。
- 子力价值、分段 PST 插值、兵型、王安全和机动性评估。
- 搜索在线程中运行，逐步显示深度、评分、节点数和用时。

规则与代码的逐项映射见 [RULES.md](RULES.md)，特殊规则演示见
[DEMO.md](DEMO.md)。

## 自测结果

MSVC 19.51 使用 `/W4 /permissive- /utf-8` 零警告构建通过。

```text
初局 depth1=20
初局 depth2=400
初局 depth3=8902
初局 depth4=197281
初局 depth5=4865609
Kiwipete depth1=48
Kiwipete depth2=2039
Kiwipete depth3=97862
```

其余规则冒烟测试均由 `chess --self-test` 自动验证。桌面端通过
`appstate` 查询获得 FEN、行棋方、合法着法和终局状态。
