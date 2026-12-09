# Keyveil

> 轻量、零依赖的 Windows 原生 **键鼠透视图 + 出招表** 悬浮层（Key + Veil）。

灵感源自 Linux Wayland 下的 [lutris/arcana](https://github.com/lutris/arcana)，专为 Windows 游戏与高效工具打造，采用原生 C++ Win32 + GDI+ `UpdateLayeredWindow` 渲染，单文件编译零外部运行库依赖。

## 核心特性
- **实时键盘 & 鼠标物理透视图**：在 Markdown 里用 ```` ```keymap ```` 代码块声明按键功能，软件自动渲染出键盘区物理键帽布局 + 鼠标俯视透视图（含左/右/中/前侧/后侧按键引线标注），一眼看清每颗键的位置与作用。
- **出招表 & 矢量指令同屏 / 一键切换**：支持 Markdown 表格、键帽胶囊 `` `R` `` 与街机矢量方向/拳脚图标（`:up: :down: :back: :fwd: :df: :lp: :mp: :hp: :lk: :mk: :hk:`），按 `F10` 或顶部标签即可在「全部 / 键鼠透视 / 出招说明」之间秒切。
- **多游戏自动切换与穿透浮窗**：
  - **全览模式（Browse）**：左侧切换所有游戏卡片，支持滚轮与 `↑/↓`，点击「钉在游戏角落」转为角落浮窗。
  - **专注角落浮窗（Focused HUD）**：半透明无边框置顶 + `WS_EX_TRANSPARENT | WS_EX_NOACTIVATE` **完全鼠标穿透不抢焦点**；通过 Frontmatter 绑定 `process: Game.exe` 可配合 `--watch` 自动识别前台游戏切换，或 `--follow Game.exe` 随游戏退出自动销毁。

## Markdown 卡片写法示例
````markdown
---
title: 侍道4 · 键鼠透视与招式
process: WayOfTheSamurai4.exe
position: bottom-right
width: 500
---

# 侍道4 · 键鼠透视与招式

```keymap
W = 前进
R = 拔收刀
MouseLeft = 轻击(长按重)
MouseRight = 防御
MouseSide1 = 重击
MouseSide2 = 拾取
```

## 常用连招
- **破防连段** — `C` 破防接 `V` 重击
````

## 常用命令行与热键
| 命令 / 热键 | 说明 |
|------|------|
| `keyveil` | 打开全览窗口浏览与切换所有卡片（默认关闭即退） |
| `keyveil <sheet>` | 以穿透浮窗模式打开指定卡片 |
| `keyveil <sheet> --follow <exe>` | 跟随指定游戏进程，前台显示、切出隐藏、游戏退出自动退出 |
| `keyveil --watch` | 自动监听前台游戏并切出对应卡片 |
| `Alt + /` / `F9` / `F10` | 呼出全览 / 显隐角落浮窗 / 切换透视图与出招表 |

## 编译（MinGW-w64 / GCC）
```bat
build.bat
```

## 致谢
* 理念与图标 Token 设计灵感来自 [lutris/arcana](https://github.com/lutris/arcana)
