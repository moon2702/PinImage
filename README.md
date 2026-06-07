# PinImage

> Wayland 桌面贴图工具 — 将任意图片置顶悬浮在桌面上

PinImage 是一个 Linux Wayland 原生贴图工具。你可以把截图、参考图、表情包钉在桌面最上层，自由拖拽、缩放、调节透明度，多张图同时管理。

## 效果

```
┌────────────────────────────────────────────┐
│  Wayland Desktop                           │
│                                            │
│    ┌──────────┐      ┌────────────┐        │
│    │  🖼️ ref  │      │   📸 photo │        │
│    │  α=0.7   │      │  α=0.9    │        │
│    │  scale=1 │      │  scale=0.5 │        │
│    └──────────┘      └────────────┘        │
│                                            │
│    🖥️ 其他窗口...                            │
│                                            │
│  [Tray: 📌 PinImage — 右键菜单]             │
└────────────────────────────────────────────┘
```

## 功能

| 功能 | 说明 |
|------|------|
| **置顶悬浮** | 图片始终在最上层（wlr-layer-shell overlay） |
| **拖拽移动** | 左键拖拽任意位置移动贴图 |
| **缩放** | 滚轮缩放（0.1x ~ 10x） |
| **透明度** | Ctrl+滚轮调节透明度 |
| **边缘 resize** | 拖拽窗口边缘 8px 区域调整大小 |
| **多图管理** | 同时贴多张图，各自独立操作 |
| **剪贴板粘贴** | Ctrl+Alt+V 从剪贴板粘贴图片 |
| **文件打开** | Ctrl+Alt+O 打开文件选择器 |
| **系统托盘** | 托盘图标 + 右键菜单（新建 / 显示隐藏 / 退出） |
| **全局热键** | 焦点不在任何贴图窗口上时，快捷键仍有效 |
| **后台运行** | `--daemon` 模式脱离终端 |
| **单实例** | 自动检测重复启动 |

## 安装

### 依赖

| 依赖 | 最低版本 | 说明 |
|------|----------|------|
| Qt 6 | 6.5 | Core, Gui, Widgets, DBus |
| wayland-client | 1.20 | Wayland 客户端库 |
| wayland-scanner | — | 协议代码生成（构建时） |
| CMake | 3.20 | 构建系统 |
| GCC / Clang | C++17 | 编译器 |

**支持的桌面环境：**

| 环境 | 支持 |
|------|------|
| Hyprland | ✅ 完整支持 |
| Sway / wlroots 系 | ✅ 完整支持 |
| KDE Plasma (KWin) | ✅ 基本支持 |
| GNOME (Mutter) | ❌ 不支持 wlr-layer-shell |

### 编译

```bash
git clone <repo-url>
cd PinImage
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

### 运行

```bash
# 贴一张图片
pinimage ~/Pictures/screenshot.png

# 同时贴多张
pinimage a.png b.jpg c.webp

# 不传参数启动（之后用快捷键贴图）
pinimage

# 后台模式
pinimage --daemon
```

## 操作

### 鼠标

| 操作 | 效果 |
|------|------|
| 左键拖拽（窗口内部） | 移动贴图 |
| 滚轮 | 缩放 |
| Ctrl + 滚轮 | 调节透明度 |
| 边缘 8px 拖拽 | 调整大小 |
| 右键双击 | 关闭贴图 |

### 快捷键

| 快捷键 | 功能 |
|--------|------|
| `Ctrl+Alt+V` | 从剪贴板粘贴图片 |
| `Ctrl+Alt+O` | 打开文件选择对话框 |
| `Ctrl+Alt+W` | 关闭当前活跃贴图 |
| `Ctrl+Alt+H` | 全局显示/隐藏所有贴图 |
| `Esc` | 关闭当前活跃贴图 |

### 托盘

| 操作 | 效果 |
|------|------|
| 右键托盘图标 | 弹出菜单（新建 / 显示隐藏 / 退出） |
| 双击托盘图标 | 从剪贴板粘贴 |

### 命令行

```
用法: pinimage [选项] [image...]

选项:
  --daemon        后台运行（脱离终端）
  -h, --help      显示帮助
  -v, --version   显示版本

参数:
  image           要贴的图片文件路径（可多个）
```

## 技术架构

| 组件 | 技术 |
|------|------|
| 语言 | C++17 |
| GUI 框架 | Qt 6 |
| 窗口协议 | wlr-layer-shell (zwlr_layer_shell_v1) |
| 渲染 | QPainter → SHM buffer (ARGB8888) |
| 全局热键 | 隐藏 EXCLUSIVE layer surface |
| 系统托盘 | QSystemTrayIcon (SNI D-Bus) |
| 构建 | CMake |

### 项目结构

```
PinImage/
├── CMakeLists.txt
├── README.md
├── docs/
│   ├── architecture.md          # 架构设计文档
│   └── desktop-app-plan.md      # 桌面化方案
├── protocols/
│   └── wlr-layer-shell-unstable-v1.xml
└── src/
    ├── main.cpp                 # 入口：QApplication + daemon + 初始化
    ├── core/
    │   ├── pin_window.h/cpp     # 单个贴图窗口
    │   └── pin_manager.h/cpp    # 多窗口管理 + 输入路由
    ├── wayland/
    │   ├── wayland_backend.h/cpp    # Wayland 连接 + 全局绑定
    │   └── shm_buffer.h/cpp         # SHM 共享内存 buffer
    ├── input/
    │   └── input_handler.h/cpp      # 鼠标手势检测
    ├── render/
    │   └── qt_renderer.h/cpp        # QPainter 渲染
    ├── hotkeys/
    │   └── keyboard_grabber.h/cpp   # 全局热键（EXCLUSIVE 层）
    ├── tray/
    │   └── tray_manager.h/cpp       # 系统托盘
    ├── daemon/
    │   └── signal_handler.h/cpp     # 信号处理
    └── config/
        └── keybinds.json            # 出厂默认键位
```

## 常见问题

**Q: 贴图窗口不显示？**

确认桌面环境支持 wlr-layer-shell：
```bash
echo $XDG_SESSION_DESKTOP   # 应为 Hyprland / sway / KDE
```

GNOME (Mutter) 不支持 wlr-layer-shell，需要安装 `gnome-shell-extension-layer-shell`。

**Q: 全局快捷键不生效？**

全局热键通过隐藏的 EXCLUSIVE 键盘层表面实现。确认：
1. Wayland compositor 支持 wlr-layer-shell v4+
2. 没有其他应用占用独占键盘焦点
3. 快捷键修饰键为 `Ctrl+Alt`

**Q: 如何退出？**

- 托盘右键菜单 → "Quit"
- 终端：`kill -TERM $(pgrep pinimage)`
- 关闭所有贴图后程序保持运行（可继续创建新贴图）

**Q: Gnome 能用吗？**

当前不支持。GNOME/Mutter 不实现 wlr-layer-shell 协议。未来可考虑为 GNOME 添加 xdg-toplevel 方案的兼容模式。

## 路线图

- [x] Phase 1: Wayland 后端 + 悬浮窗口
- [x] Phase 2: QPainter 图片渲染
- [x] Phase 3: 鼠标拖拽 + 滚轮缩放 + 透明度
- [x] Phase 4: 多图管理 + 剪贴板 + 文件打开
- [x] Phase 5: QApplication + daemon + 托盘 + 全局热键
- [ ] Phase 6: .desktop + 安装包
- [ ] Phase 7: Hyprland global-shortcuts 协议注册
- [ ] Phase 8: 快捷键 JSON 配置加载
- [ ] Phase 9: 拖放支持（文件管理器拖入图片）

## License

MIT
