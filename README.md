<p align="center">
  <img src="assets/icon.png" width="84" alt="Keyveil" />
</p>

<h1 align="center">Keyveil</h1>

<p align="center">
  轻量原生 Windows 游戏键位透视图与游戏内极简磨砂浮层<br/>
  单文件 · 零外挂 DLL · 关闭编辑面板自动释放前端进程
</p>

<p align="center">
  <img src="assets/previews/main-keyboard.png" width="860" alt="Keyveil 键鼠透视主面板" />
</p>

---

## 核心特性

- **双引擎分体架构（高颜值 + 零后台负担）**
  - **主管理面板**：Win11 原生 `Acrylic` 磨砂玻璃 + 动态直调系统内置 WebView2（无需外挂 `WebView2Loader.dll`，仍为单一可执行文件）；收起到托盘或钉到游戏角落后自动销毁前端实例，不留浏览器子进程常驻后台。
  - **游戏内极轻 HUD**：纯原生 Direct2D + DirectWrite 灰度抗锯齿渲染，鼠标穿透、零帧率开销、静态 0% CPU。
- **实体外设透视 & 原地录字**
  - **65%（68 键） / 75%（84 键）** 1:1 真实物理比例机械键盘一键切换，支持 `Fn` 组合键条；
  - 单色人体工学鼠标 + 工业矢量 Xbox 手柄独立视图（切到手柄页自动切换）；
  - 点击任意键盘键帽、鼠标按键或手柄按键原地弹窗录字，无需手改 Markdown，所有改动实时落盘 `~/.config/keyveil/sheets/*.md`。
- **顶栏游戏标签栏**
  - 鼠标左右拖拽自由排序并持久化记忆，多方案支持滚轮横向滚动；
  - 一键绑定运行中的游戏窗口进程，开启「自动切游」后切到哪款游戏自动切对应键位。
- **双形态游戏内 HUD & 按住偷看**
  - `F10` 实时切换 **极简速查条**（KeyClu 风） / **无外框浮空键帽**（OverKeys 风）；
  - 支持 **按住偷看**（`~` / `左 Alt` / `CapsLock`），按住瞄一眼，松手立即隐身；
  - `F8` 解锁拖拽浮层位置 + 滚轮调节透明度，每款游戏独立记忆坐标。

<p align="center">
  <img src="assets/previews/main-gamepad.png" width="49%" alt="Xbox 手柄透视" />
  <img src="assets/previews/hud-overlay.png" width="49%" alt="游戏内极简磨砂 HUD" />
</p>

---

## 快捷键与托盘操作

| 操作 / 快捷键 | 说明 |
|---|---|
| **左键单击托盘图标** / `Alt + /` | 秒开 / 收起主管理面板 |
| **右键托盘图标** | 开关游戏浮层、切换形态、自动切游、打开配置目录、退出 |
| `F8` | 解锁 / 锁定游戏浮层拖拽（解锁时滚轮调节透明度） |
| `F9` | 切换当前游戏的多场景页（如步行 / 载具 / 拔刀） |
| `F10` | 切换游戏浮层形态（极简速查条 / 无外框浮空键帽） |
| `~` / `左 Alt` / `CapsLock` | 按住偷看（在顶栏设置中启用） |

---

## 命令行与启动器联动

```bash
# 直接打开主面板并驻留托盘（推荐建桌面快捷方式）
keyveil.exe

# 静默驻留托盘
keyveil.exe --tray

# 联动游戏启动器：加载指定键位并跟随游戏进程，游戏退出后自动收起/退出
keyveil.exe --sheet way-of-the-samurai-4 --follow WayOfTheSamurai4.exe

# 开启自动切游 + 浮空键帽形态 + 按住 ~ 偷看
keyveil.exe --watch --used-only --peek ~
```

---

## 从源码构建

仅需 MinGW-w64（如 `w64devkit`）+ Windows 10/11：

```bat
build.bat
```

编译产物为单个无外部 DLL 依赖的 `keyveil.exe`（自动链接 `d2d1`、`dwrite`、`dwmapi`、`ole32` 并内嵌图标与前端资源）。

## License

[MIT](LICENSE)
