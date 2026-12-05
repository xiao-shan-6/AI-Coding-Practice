# AI 国际象棋

一个仅依赖 C++17 标准库的终端国际象棋程序，包含完整规则、UCI
接口、人机对战、SAN/UCI 记谱、迭代加深搜索和自测工具。

## 构建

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

## 运行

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

## 实现摘要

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

其余规则冒烟测试均由 `chess --self-test` 自动验证。
