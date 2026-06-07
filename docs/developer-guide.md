# PinImage Developer Guide

> 构建、架构、扩展指南

---

## 1. 构建

### 依赖

| 包 | 版本 | 用途 |
|----|------|------|
| Qt 6 | ≥ 6.5 | Core, Gui, Widgets, DBus, Test |
| wayland-client | ≥ 1.20 | Wayland 协议 |
| wayland-scanner | — | 协议 XML → C 代码生成 |
| CMake | ≥ 3.20 | 构建 |
| GCC / Clang | C++17 | 编译 |

```bash
# Arch Linux
sudo pacman -S qt6-base qt6-wayland wayland

# Ubuntu/Debian
sudo apt install qt6-base-dev qt6-wayland libwayland-dev
```

### 编译

```bash
git clone <repo>
cd PinImage
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/pinimage image.png
```

### 测试

```bash
cmake -B build_tests -S tests
cmake --build build_tests
cd build_tests && ctest --output-on-failure
```

---

## 2. 架构概述

```
┌──────────────────────────────────────────────────────┐
│                   PinImageApp                         │
│  QApplication 子类 — 拥有全部子系统生命周期             │
│                                                      │
│  ┌─────────────┐  ┌──────────────┐  ┌─────────────┐ │
│  │  TrayManager │  │  PinManager  │  │KeyboardGrab- │ │
│  │  (托盘菜单)   │  │  (窗口集合)   │  │ ber(全局热键) │ │
│  └─────────────┘  └──────┬───────┘  └──────┬──────┘ │
│                          │                  │         │
│                    ┌─────▼──────┐           │         │
│                    │ PinWindow  │ (1..N)    │         │
│                    │ wl_surface │           │         │
│                    │ ShmBuffer  │           │         │
│                    │ InputHndlr │           │         │
│                    │ QtRenderer │           │         │
│                    └─────┬──────┘           │         │
│                          │                  │         │
│  ┌───────────────────────▼──────────────────▼──────┐ │
│  │              WaylandBackend                      │ │
│  │  wl_display, wl_registry, QSocketNotifier       │ │
│  └──────────────────────┬──────────────────────────┘ │
│                         │                            │
│  ┌──────────────────────▼──────────────────────────┐ │
│  │            ClipboardManager                      │ │
│  │  wl_data_device (原始 Wayland 剪贴板)            │ │
│  └─────────────────────────────────────────────────┘ │
└──────────────────────────────────────────────────────┘
```

### 分层

| 层 | 模块 | 职责 |
|----|------|------|
| **应用** | `PinImageApp`, `main.cpp` | 生命周期、daemon、信号 |
| **业务** | `PinManager`, `PinWindow` | 贴图管理、窗口操作 |
| **输入** | `InputHandler`, `KeyboardGrabber` | 鼠标手势、全局热键 |
| **渲染** | `QtRenderer` | QPainter → SHM 缓冲区 |
| **平台** | `WaylandBackend`, `ShmBuffer` | wl_display、协议、缓冲区 |
| **集成** | `TrayManager`, `ClipboardManager`, `SignalHandler` | 系统托盘、剪贴板、信号 |

### 关键设计决策

1. **双 Wayland 连接**：Qt 内部一个，我们自己的 `WaylandBackend` 一个。剪贴板走自己的连接（`wl_data_device_manager`）。
2. **全局热键**：1×1 的 `zwlr_layer_surface_v1` + `KEYBOARD_INTERACTIVITY_EXCLUSIVE`。compositor 在没有其他焦点时把键盘路由给它。
3. **事件路由**：`PinManager` 注册全局 `wl_seat` 监听器，通过 `surfaceMap_` 查找 `PinWindow` 转发事件。
4. **Show/Hide**：移动 margin 到 -99999（屏幕外），不销毁 layer surface。

---

## 3. 类图

```
PinImageApp (QApplication)
├── WaylandBackend (wl_display, globals)
├── PinManager
│   ├── PinWindow[1..N]
│   │   ├── ShmBuffer (wl_shm_pool + wl_buffer)
│   │   ├── InputHandler (state machine)
│   │   └── QtRenderer (QPainter)
│   └── surfaceMap_ (wl_surface* → PinWindow*)
├── KeyboardGrabber (1x1 EXCLUSIVE layer surface)
├── ClipboardManager (wl_data_device + QSocketNotifier)
├── TrayManager (QSystemTrayIcon)
└── SignalHandler (QTimer polling std::atomic)
```

### 数据流

```
剪贴板粘贴:
  Keyboard → PinManager::handleKeyboardKey()
          → ClipboardManager::requestImage()
          → wl_data_offer.receive → pipe fd → QSocketNotifier
          → QImage::fromData → PinManager::createPin()

鼠标拖拽:
  wl_pointer.motion → PinManager (static callback)
                    → surfaceMap_ lookup → PinWindow
                    → InputHandler::onPointerMotion
                    → onDrag callback → set_margin + commit

全局热键:
  wl_keyboard.key → PinManager (pmKbdKey callback)
                  → handleKeyboardKey()
                  → ctrl+alt+V → pasteFromClipboard
```

---

## 4. 如何添加新功能

### 添加新的快捷键

1. 在 `PinManager::handleKeyboardKey()` 中添加 key 判断分支
2. 调用对应的方法（如 `pasteFromClipboard()`）
3. 更新 `docs/` 中的快捷键文档

### 添加新的贴图来源

1. 在 `src/capture/` 创建类，实现 `requestImage(callback)` 接口
2. 在 `PinImageApp::initPinSystem()` 中初始化
3. 绑定到快捷键或托盘菜单

### 支持新的合成器

1. 检测合成器类型（检查 `XDG_CURRENT_DESKTOP` 或 registry globals）
2. 为全局热键实现合成器特定协议（Phase 7: Hyprland global-shortcuts）
3. 在 `KeyboardGrabber` 中添加回退路径

### 添加 UI 功能到 PinWindow

1. 修改 `PinWindow` 类添加新状态（如旋转角度）
2. 在 `InputHandler` 中添加新手势检测
3. 在 `QtRenderer` 中应用变换

---

## 5. 添加依赖

1. 更新 `CMakeLists.txt` 的 `find_package` 或 `pkg_check_modules`
2. 在 `docs/developer-guide.md` 和 `README.md` 中更新依赖列表
3. 用 `#ifdef` 或运行时检测处理缺失依赖

---

## 6. 调试

### Wayland 协议调试

```bash
WAYLAND_DEBUG=1 ./build/pinimage image.png 2>&1 | grep -E 'layer_shell|zwlr|error'
```

### 日志

```bash
QT_LOGGING_RULES="*.debug=true" ./build/pinimage image.png
```

关键日志前缀：
- `[clip]` — ClipboardManager
- `[drag]` / `[scroll]` — InputHandler
- `[PinManager]` — PinManager
- `[KeyboardGrabber]` — KeyboardGrabber

### GDB

```bash
gdb --args ./build/pinimage image.png
(gdb) break PinWindow::redraw
(gdb) run
```

---

## 7. 代码规范

- **头文件保护**: `#pragma once`
- **命名**: 类 `CamelCase`，方法 `camelCase()`，成员 `trailing_`
- **静态回调**: 使用 `static` 自由函数 + `void* data` 传递 `this`
- **公共成员**: 仅在被 C 回调访问时使用（标记 `public for static callback`）
- **内存**: `std::unique_ptr` 管理所有权，Wayland 对象手动 destroy
- **注释**: Doxygen `/**` 风格用于公共 API

### 示例 (Doxygen)

```cpp
/**
 * @brief Allocate a shared-memory buffer for pixel data.
 * @param shm   Wayland shared-memory global.
 * @param width  Buffer width in pixels.
 * @param height Buffer height in pixels.
 * @return true on success, false if allocation fails.
 */
bool init(wl_shm* shm, int width, int height);
```

---

## 8. 已知限制

| 限制 | 说明 |
|------|------|
| GNOME 不支持 | mutter 不实现 wlr-layer-shell |
| 无法文本粘贴 | 仅支持图片剪贴板（image/png 等） |
| 无旋转支持 | 图像仅支持缩放，不支持旋转 |
| 启动时无动画 | PinWindow 直接出现在最终状态 |
| 单显示器偏移 | 多显示器时 margin 计算需改进 |
