# 国际象棋素材包 · Chess Asset Pack

12 枚棋子（矢量 SVG + 4 种尺寸 PNG）+ 6 套棋盘配色 + 初始摆位整图。
全部为本包内程序化生成，**无版权限制（CC0 / 公有领域），可商用、可修改、可再分发，无需署名**。

---

## 目录结构

```
chess-assets/
├─ preview.html                     ← 双击打开，可视化预览全部素材（含可点击棋盘）
├─ README.md
├─ pieces/
│  ├─ svg/
│  │   ├─ w_king.svg  w_queen.svg  w_rook.svg  w_bishop.svg  w_knight.svg  w_pawn.svg
│  │   └─ b_king.svg  b_queen.svg  b_rook.svg  b_bishop.svg  b_knight.svg  b_pawn.svg
│  └─ png/
│      └─ {w|b}_{king|queen|rook|bishop|knight|pawn}_{64|128|256|512}.png   ← 48 个，透明底
├─ boards/
│  ├─ board_classic_800.png         带坐标棋盘（a1 深色格，标准朝向）
│  ├─ board_classic_800_plain.png   无坐标
│  ├─ board_classic_800_flipped.png 翻转（黑方视角，坐标同时翻转）
│  ├─ setup_classic_800.png         初始摆位整图（棋盘 + 32 子）
│  ├─ board_classic.svg             矢量棋盘
│  ├─ tiles/light_classic.png       单格纹理 128×128（可平铺）
│  ├─ tiles/dark_classic.png
│  └─ …（classic / green / blue / gray / walnut / ice 六套，命名规则相同）
└─ tools/
   ├─ pieces.py     ← 棋子几何定义（改形状只需改这里）
   ├─ render.py     ← 重新生成全部 PNG/SVG
   └─ sheet.py      ← 生成校对拼版图
```

**命名规则**：`{颜色}_{棋子}_{像素}.png`，颜色 `w`＝白 / `b`＝黑，棋子 `king / queen / rook / bishop / knight / pawn`。
中文对照：王 / 后 / 车 / 象 / 马 / 兵。

---

## 规格

| 项目 | 值 |
|---|---|
| 棋子画布 | 100 × 100（viewBox），图形底部基线 y = 90，整体以 (50,90) 为锚点放大 1.10 倍；12 枚棋子按真实比例统一缩放 |
| PNG 尺寸 | 64 / 128 / 256 / 512（正方形，透明背景，4× 超采样抗锯齿） |
| 棋盘 | 800 × 800，每格 100 × 100，a1 为深色格（FIDE 标准朝向） |
| 棋子配色 | 白：填充渐变 `#FFFDF6 → #DED4C2`，描边 `#1A1612`<br>黑：填充渐变 `#4A4844 → #121110`，描边 `#000000` |
| 底图透明 | 是（RGBA） |

### 棋盘色值

| 主题 | 浅格 | 深格 | 文件 |
|---|---|---|---|
| classic 经典木 | `#EEDABA` | `#B58863` | `board_classic_*` |
| green 草绿 | `#EEEED2` | `#769656` | `board_green_*` |
| blue 天蓝 | `#DEE3E6` | `#8CA2AD` | `board_blue_*` |
| gray 灰 | `#F0F0F0` | `#9E9E9E` | `board_gray_*` |
| walnut 胡桃 | `#E9D6BD` | `#966C4E` | `board_walnut_*` |
| ice 冰蓝 | `#F2F6FA` | `#A8BACE` | `board_ice_*` |

坐标墨色：浅色格上用 `#3A2A1A`，深色格上用 `#F8F4EA`。

---

## 用法

### 1. 网页 / Electron / WebView

```html
<!-- 棋子直接在棋盘格子里居中 -->
<img src="pieces/png/w_knight_128.png" alt="N">
```

```css
/* 用 SVG 当背景，任意缩放不糊 */
.piece-w-queen {
  background: url("pieces/svg/w_queen.svg") center/contain no-repeat;
}
```

`preview.html` 里有一份 20 行的 Canvas/DOM 棋盘模板，复制即可用。

### 2. C++ · SFML 3

```cpp
#include <SFML/Graphics.hpp>
#include <array>
#include <string>

// 棋子编号：0..5 = 王后车象马兵（白），6..11 = 同上（黑）
static const char* kNames[6] = {"king","queen","rook","bishop","knight","pawn"};

int main() {
    const int SQ = 100, N = 8;
    sf::RenderWindow win(sf::VideoMode({SQ*N, SQ*N}), "Chess");

    std::array<sf::Texture, 12> tex;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 6; ++i) {
            auto& t = tex[c*6 + i];
            if (!t.loadFromFile(std::string("assets/pieces/png/")
                                + (c ? "b_" : "w_") + kNames[i] + "_128.png"))
                return 1;
            t.setSmooth(true);
        }

    // 棋盘底图直接贴一张 800x800 PNG 最省事
    sf::Texture boardTex;
    if (!boardTex.loadFromFile("assets/boards/board_classic_800.png")) return 1;
    sf::Sprite board(boardTex);

    while (win.isOpen()) {
        for (auto e = win.pollEvent(); e; e = win.pollEvent())
            if (e->is<sf::Event::Closed>()) win.close();

        win.clear();
        win.draw(board);
        // 示例：白王放 e1（file e = 4, rank 1 = 第 7 行）
        sf::Sprite king(tex[0]);
        king.setPosition({4.f*SQ, 7.f*SQ});
        win.draw(king);
        win.display();
    }
}
```

> SFML 2.6 写法差异：`sf::Texture tex; tex.loadFromFile(...)` 改成 `sf::Texture tex("file.png")`，
> `sf::RenderWindow win(sf::VideoMode(800,800), "Chess")` 改成旧构造，`win.pollEvent(e)` 是传出参数形式。

**坐标换算**（a1 = 左下角深色格）：

```cpp
// file: 'a'..'h' -> 0..7   rank: 1..8 -> 7..0（屏幕 y 向下）
sf::Vector2f squareToPixel(int file, int rank) {   // rank 0..7，0 = 第 1 横排
    return { file * SQ, (7 - rank) * SQ };
}
```

### 3. C++ · raylib

```cpp
Texture2D t = LoadTexture("assets/pieces/png/w_knight_128.png");
DrawTexture(t, x, y, WHITE);   // 直接可缩放
```

### 4. 终端 / 控制台（零素材兜底）

如果你先做纯控制台版，用 Unicode 国际象棋字符即可，不必加载图片：

| 棋子 | 白 | 黑 |
|---|---|---|
| 王 | ♔ U+2654 | ♚ U+265A |
| 后 | ♕ U+2655 | ♛ U+265B |
| 车 | ♖ U+2656 | ♜ U+265C |
| 象 | ♗ U+2657 | ♝ U+265D |
| 马 | ♘ U+2658 | ♞ U+265E |
| 兵 | ♙ U+2659 | ♟ U+265F |

```cpp
// 推荐做法：统一用「实心」黑棋字符 ♚♛♜♝♞♟，再用颜色区分阵营，
// 因为空心白棋字符在浅色格子上几乎看不见。
const char* glyph = "♚♛♜♝♞♟";
// Windows 控制台需先设为 UTF-8 + 等宽字体：
//   SetConsoleOutputCP(CP_UTF8);
//   字体选 "Consolas" 或 "Cascadia Mono"（含这些字形），或直接渲染到图形窗口。
```

---

## 想换成「经典 Staunton」外观？

本包是自绘的极简几何风，统一、干净、体量一致。如果你要传统雕刻感（国际棋联出版物、Lichess 那种），推荐这几个公认的免费棋集，改一下文件名即可无缝替换：

| 棋集 | 风格 | 许可 |
|---|---|---|
| **cburnett**（Wikimedia 标准棋集，Lichess 默认） | 经典描边 | CC BY-SA 3.0 |
| **Merida** | 传统雕刻 | GPL v2+ / 免费使用 |
| **Chessnut** | 扁平现代 | CC BY 4.0 |
| **Alpha**（lichess 内） | 极简线条 | CC0 |

替换规则：把它们的文件改成本包的 `w_king.svg` 这类命名，代码一行不用动。

---

## 重新生成 / 改样式

```bash
cd tools
python render.py     # 重新输出全部 PNG + SVG + 棋盘
python sheet.py      # 输出校对拼版图 tools/contact_sheet.png
```

改棋子形状只动 `tools/pieces.py`：每个棋子是一组几何图元（`circle` / `path` / `line`），画布 100×100，底部基线 y=90，改完跑 `render.py` 即可。

调整配色改 `tools/render.py` 顶部的 `WHITE` / `BLACK`（填充渐变两端色 + 描边色）与 `THEMES`（六套棋盘色）。

---

## 许可

本包内全部图形由 `tools/` 下的脚本生成，作者放弃全部权利，**CC0 1.0 公有领域**：
可商用、可闭源、可修改、可再分发，无需署名、无需保留本文件。
