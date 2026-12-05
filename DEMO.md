# 特殊规则演示

以下演示既可在交互界面逐行输入，也可直接使用 `tests/` 中的输入文件。

## 开局与王车易位

依次输入：

```text
e2e4
e7e5
g1f3
b8c6
f1c4
g8f6
O-O
fen
```

最终 FEN：

```text
r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQ1RK1 b kq - 5 4
```

白王从 `e1` 到 `g1`，白车从 `h1` 到 `f1`，白方两侧易位权均已消失。

## 吃过路兵

依次输入：

```text
e2e4
a7a6
e4e5
d7d5
e5d6
```

黑兵刚完成 `d7d5` 双步，与白兵并列在第五横线。白方立即走
`e5d6`，黑兵从 `d5` 被移除，白兵落在 `d6`。

## 升变四选一

依次输入：

```text
setfen 7k/P7/8/8/8/8/8/7K w - - 0 1
a7
a8
q
```

目标格输入后，程序列出 `q=后 r=车 b=象 n=马`。这里选择 `q`
升变为后；也可以选择其他三项。

## 双方同意和棋

双人模式下输入：

```text
draw
y
```

第一步发起提议，第二步确认后对局结束。人机模式只需输入 `draw`，
AI 会根据局面决定接受或拒绝。

## UCI 一步杀

在 UCI 模式中：

```text
uci
isready
position fen 7k/8/5KQ1/8/8/8/8/8 w - - 0 1
go depth 3
```

程序输出 `score mate 1`，最佳着法为 `g6g7`。
