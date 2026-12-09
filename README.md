# Keyveil

> 轻量、零依赖的 Windows 原生 Markdown 游戏键位 / 出招表悬浮层（Key + Veil）。

灵感源自 Linux Wayland 下的 [lutris/arcana](https://github.com/lutris/arcana)，专为 Windows（边框/无边框窗口全屏游戏及桌面高效工具）重制，采用原生 C++ Win32 + GDI+ `UpdateLayeredWindow` 渲染，单文件编译零外部运行库依赖。

## 核心特性
- **纯 Markdown 数据源**：每个游戏或工具对应 `sheets/*.md` 中的一个文件，即写即生效。
- **内置键帽与街机矢量图标**：
  - 行内反引号 `` `R` `` / `` `Ctrl+S` `` 自动渲染为高亮圆角键帽；
  - 支持方向与拳脚短码（`:up: :down: :back: :fwd: :uf: :ub: :df: :db:` 与 `:lp: :mp: :hp: :fp: :bp: :punch: :lk: :mk: :hk: :fk: :bk: :kick:`），矢量绘制无惧高 DPI 缩放。
- **双模式随心切换**：
  - **全览模式（Browse）**：居中暗紫卡片，左侧切换所有卡片，支持滚轮阅读、`↑/↓` 切换、`Esc` 收起，点击 **「钉在游戏角落」** 即刻转为浮窗。
  - **专注角落浮窗（Focused HUD）**：无边框半透明置顶贴附屏幕四角，带 `WS_EX_TRANSPARENT | WS_EX_NOACTIVATE` **完全鼠标穿透且不抢游戏焦点**。
- **游戏进程自动联动**：在 Markdown 头部 Frontmatter 绑定 `process: Game.exe`，可通过 `--watch` 多游戏自动切换或 `--follow Game.exe` 随游戏生命周期退出（零后台残留）。

## Markdown 卡片示例
```markdown
---
title: 街头霸王5 · 出招速查
process: StreetFighterV.exe
position: bottom-right
width: 370
---

# 街头霸王5 · 基础与指令

## 经典指令
| 招式 | 指令 |
|------|------|
| 波动拳 | :down: :df: :fwd: + :punch: |
| 升龙拳 | :fwd: :down: :df: + :punch: |
```

## 常用命令行参数与热键
| 命令 | 说明 |
|------|------|
| `keyveil` | 打开全览浏览窗口（默认关闭即退，不驻留后台） |
| `keyveil <sheet>` | 以角落穿透浮窗模式打开指定卡片（如 `keyveil vim`） |
| `keyveil <sheet> --follow <exe>` | 跟随指定游戏进程，仅游戏在前台时显示，游戏退出自动退出 |
| `keyveil --watch` | 自动监听当前前台进程，匹配对应 `process:` 的卡片并切换 |
| `keyveil --toggle` / `--hide` / `--quit` | 通过单实例 IPC 切换显隐 / 后台待命 / 彻底退出 |

* **全局热键**：`Alt + /` 呼出或收起全览面板；`F9` 在穿透浮窗模式下快速隐藏/恢复显示。

## 卡片查找优先级
1. 环境变量 `KEYVEIL_DIR`
2. 程序同级目录 `sheets\` 或 `cheatsheets\`
3. 当前工作目录 `sheets\`
4. `%USERPROFILE%\.config\keyveil\sheets`

## 编译（MinGW-w64 / GCC）
运行根目录 `build.bat`，或执行：
```bat
g++ -O2 -std=c++17 -mwindows -municode -static src\main.cpp -o keyveil.exe -lgdiplus -luser32 -lgdi32 -lshell32
```

## 致谢
* 理念与图标Token设计灵感来自 [lutris/arcana](https://github.com/lutris/arcana)
