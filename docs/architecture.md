# PinImage — 贴图工具架构设计文档

> Linux Wayland 桌面环境下的图片置顶悬浮工具

---

## 1. 项目概述

PinImage 是一个 Linux Wayland 原生贴图工具，支持将任意图片置顶悬浮在桌面上，可拖拽移动、缩放、调节透明度，支持多图管理。

| 属性 | 值 |
|------|-----|
| **语言** | C++17 |
| **GUI 框架** | Qt 6.5+ |
| **窗口协议** | Wayland (wlr-layer-shell) |
| **构建系统** | CMake 3.20+ |
| **目标 compositor** | wlroots (Hyprland, Sway), KDE KWin |

---

## 2. 需求摘要

### 2.1 核心功能

- 图片置顶悬浮（always-on-top），可鼠标拖拽移动
- 鼠标滚轮缩放 / 边缘拖拽调整大小
- 滚轮调节透明度
- 多图管理：同时贴多张，各自独立操作
- 全局隐藏/显示所有贴图
- 贴图来源：系统剪贴板粘贴、文件载入、截图

### 2.2 第一期目标

功能完整版：以上全部核心功能。

---

## 3. 技术栈选型

### 3.1 推荐方案：Qt6 (C++) + 原生 `zwlr_layer_shell_v1`

| 组件 | 选型 | 理由 |
|------|------|------|
| **GUI 框架** | Qt 6.5+ (C++) | 内置 Wayland backend、QImage/Pixmap 图像加载、QClipboard 剪贴板、成熟的信号槽机制 |
| **Wayland 层协议** | `zwlr_layer_shell_v1` (手动集成) | Qt 不直接封装 layer-shell，通过手动注册协议实现 always-on-top 悬浮层 |
| **图像渲染** | QPainter (Phase 1) / QOpenGLWidget (Phase 2) | QPainter 处理 2D 贴图足够；大量图片时升到 OpenGL 纹理 |
| **剪贴板** | QClipboard + `wl_data_device_manager` | Qt 已封装 Wayland 剪贴板，直接使用 |
| **截图** | D-Bus 调用 `xdg-desktop-portal` | Wayland 安全模型下唯一跨 compositor 方案；wlroots 环境可额外支持 `grim` 子进程调用 |
| **构建系统** | CMake 3.20+ | C++/Qt 项目标准 |

### 3.2 备选方案对比

| 维度 | Qt6 C++ | Raw Wayland + Cairo | GTKmm 4 | SDL2 |
|------|---------|---------------------|---------|------|
| layer-shell | ⚠️ 需手动扩展 | ✅ 原生支持 | ⚠️ 需手动 | ❌ 不支持 |
| 图像格式 | ✅ 全格式 | ⚠️ 需 stb_image | ✅ GdkPixbuf | ⚠️ SDL_image |
| 剪贴板 | ✅ QClipboard | ❌ 手动 wl_data | ✅ GtkClipboard | ❌ 不支持Wayland剪贴板 |
| 代码量 | 中 (~3K行) | 高 (~8K行) | 中 | 低但功能受限 |
| 依赖体积 | ~50MB | ~2MB | ~30MB | ~5MB |
| **推荐度** | ⭐⭐⭐ | ⭐⭐ | ⭐ | ⭐ |

---

## 4. 系统架构 (C4 模型)

### 4.1 Container 图

```
┌─────────────────────────────────────────────────────────┐
│                      User Input                          │
│            (mouse drag/scroll, keyboard shortcuts)       │
└────────────────────┬────────────────────────────────────┘
                     │
┌────────────────────▼────────────────────────────────────┐
│                  PinImage Application                     │
│                                                          │
│  ┌──────────┐  ┌──────────────┐  ┌───────────────────┐  │
│  │  Capture  │  │  PinManager  │  │   InputHandler    │  │
│  │  - clip   │  │  - create    │  │   - drag detect   │  │
│  │  - portal │  │  - hide/show │  │   - resize edge   │  │
│  │  - file   │  │  - arrange   │  │   - scroll zoom   │  │
│  └────┬─────┘  └──────┬───────┘  └────────┬──────────┘  │
│       │               │                    │             │
│       │         ┌─────▼──────┐             │             │
│       │         │  PinWindow │◄────────────┘             │
│       └────────►│  - image   │                            │
│                 │  - opacity │                            │
│                 │  - scale   │                            │
│                 │  - pos     │                            │
│                 └─────┬──────┘                            │
│                       │                                   │
└───────────────────────┼───────────────────────────────────┘
                        │
┌───────────────────────▼───────────────────────────────────┐
│               Wayland Protocol Layer                       │
│                                                            │
│  ┌──────────────────┐  ┌──────────────────────────────┐   │
│  │  zwlr_layer_shell │  │  wl_data_device_manager     │   │
│  │  (always-on-top)  │  │  (clipboard)                │   │
│  └────────┬─────────┘  └──────────────┬───────────────┘   │
│           │                           │                    │
│  ┌────────▼───────────────────────────▼───────────────┐   │
│  │              wl_compositor / wl_shm                  │   │
│  │              (surface & buffer management)           │   │
│  └────────────────────────┬───────────────────────────┘   │
│                            │                               │
└────────────────────────────┼───────────────────────────────┘
                             │
┌────────────────────────────▼───────────────────────────────┐
│                   Wayland Compositor                        │
│            (Hyprland / Sway / KWin / Mutter)                │
└────────────────────────────────────────────────────────────┘
```

### 4.2 数据流 — 创建贴图

```
[用户按 Ctrl+V 粘贴]
        │
        ▼
  ClipboardSource::getImage()
        │
        ▼
  PinManager::createPin(image)
        │
        ├──► WaylandBackend::createSurface()
        │       └── wl_compositor_create_surface()
        │
        ├──► WaylandBackend::createLayerSurface(surface, OVERLAY)
        │       └── zwlr_layer_shell_v1_get_layer_surface()
        │       └── set_anchor(TOP | LEFT)
        │       └── set_size(image.width, image.height)
        │
        ├──► PinWindow(image, surface)
        │       └── InputHandler 绑定 wl_pointer 事件
        │       └── Renderer 绘制 image → wl_buffer → commit
        │
        └──► PinManager::windows_.push_back(pinWindow)
```

### 4.3 数据流 — 交互

```
[用户鼠标操作]
        │
        ▼
  InputHandler 分发
        │
        ├── 拖拽移动
        │   └── PinWindow::move(delta)
        │       └── zwlr_layer_surface_v1_set_position()
        │
        ├── 滚轮 (无修饰键)
        │   └── PinWindow::setScale(scale + delta)
        │       └── re-render + commit
        │
        ├── 滚轮 (Ctrl按下)
        │   └── PinWindow::setOpacity(opacity + delta)
        │       └── re-render + commit
        │
        └── 边缘拖拽
            └── PinWindow::resize(delta)
                └── zwlr_layer_surface_v1_set_size()

[用户全局快捷键隐藏/显示]
        │
        ▼
  PinManager::toggleAll()
        │
        └── 遍历 windows_:
            ├── 隐藏: zwlr_layer_surface_v1_destroy()
            └── 显示: 重新创建 layer_surface + commit
```

---

## 5. 核心类设计

### 5.1 类图

```
PinManager (1) ─────────────────────────────────────────────
│  - vector<unique_ptr<PinWindow>> windows_
│  - bool global_visible_ = true
│  - WaylandBackend* backend_
│
│  + createPin(image_data) → PinWindow*
│  + removePin(id)
│  + toggleAll()            // 全局隐藏/显示
│  + forEachPin(fn)

PinWindow (1 per image) ────────────────────────────────────
│  - QImage image_
│  - double scale_ = 1.0
│  - double opacity_ = 1.0
│  - QPoint position_
│  - wl_surface* surface_
│  - zwlr_layer_surface_v1* layer_surface_
│  - ShmBuffer* buffer_
│  - InputHandler* input_handler_
│
│  + setImage(QImage)
│  + setScale(double)
│  + setOpacity(double)
│  + move(QPoint)
│  + resize(QSize)
│  + render()              // 绘制帧到 buffer
│  + commit()              // wl_surface_commit
│  + close()

WaylandBackend (1, shared) ─────────────────────────────────
│  - wl_display* display_
│  - wl_registry* registry_
│  - wl_compositor* compositor_
│  - wl_shm* shm_
│  - zwlr_layer_shell_v1* layer_shell_
│  - wl_seat* seat_
│  - wl_data_device_manager* data_mgr_
│
│  + init()
│  + createSurface() → wl_surface*
│  + createLayerSurface(surface, layer, ns) → zwlr_layer_surface_v1*
│  + roundtrip()
│  + dispatch()

InputHandler (per PinWindow) ────────────────────────────────
│  - PinWindow* target_
│  - enum State { Idle, Dragging, Resizing }
│  - enum Edge { None, Top, Bottom, Left, Right,
│                TopLeft, TopRight, BottomLeft, BottomRight }
│  - QPoint drag_anchor_
│  - Edge active_edge_
│
│  + onPointerEnter(wl_pointer*)
│  + onPointerMotion(wl_pointer*, x, y)
│  + onPointerButton(wl_pointer*, button, state)
│  + onPointerAxis(wl_pointer*, axis, value)
│  + onKeyboardKey(wl_keyboard*, key, state)

CaptureSource (abstract) ────────────────────────────────────
│  + getImage() → QImage

ClipboardSource : CaptureSource ─────────────────────────────
│  + getImage() → QImage    // from QClipboard (wl_data_device)

FileSource : CaptureSource ──────────────────────────────────
│  + getImage(path) → QImage

ScreenshotPortal : CaptureSource ────────────────────────────
│  + getImage() → QImage    // via xdg-desktop-portal D-Bus
│  - requestScreenshot()
│  - handleResponse(QImage)

ShmBuffer ───────────────────────────────────────────────────
│  - wl_shm_pool* pool_
│  - wl_buffer* buffer_
│  - void* data_
│  - int width_, height_, stride_
│
│  + init(wl_shm*, width, height)
│  + data() → void*
│  + buffer() → wl_buffer*
│  + resize(width, height)

KeybindManager (1, shared) ──────────────────────────────────
│  - QHash<Action, vector<QKeySequence>> bindings_
│  - QString config_path_
│  - const QHash<Action, vector<QKeySequence>> defaults_
│
│  + load(path)             // 从 JSON 加载
│  + save(path)             // 保存到 JSON
│  + bindingsFor(Action) → vector<QKeySequence>
│  + resolve(wl_keyboard_key, modifiers) → optional<Action>
│  + resetToDefaults()

Renderer ────────────────────────────────────────────────────
│  + render(QImage, double scale, double opacity,
│           ShmBuffer* target)
```

---

## 6. Wayland 协议层关键决策

### 6.1 ADR-001：窗口角色选择 `zwlr_layer_shell_v1`

| 维度 | `zwlr_layer_shell_v1` | `xdg_toplevel` |
|------|----------------------|----------------|
| **Always-on-top** | ✅ 原生支持，`layer=OVERLAY` | ❌ 需 compositor 特别配合 |
| **无边框/无标题栏** | ✅ 默认无装饰 | ❌ compositor 可能加阴影 |
| **点击穿透** | ✅ `INPUT_REGION` 控制 | ❌ 不原生支持 |
| **跨 compositor** | ⚠️ wlroots + KDE: ✅，GNOME: ❌ | ✅ 全支持 |
| **多 surface 管理** | ✅ 命名空间隔离 | ❌ 需自己管理 |

**决策：使用 `zwlr_layer_shell_v1`**

- Layer: `ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY`
- 锚点: `TOP | LEFT`（允许自由定位）
- 键盘交互: `ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND`

**风险与缓解：**

| 风险 | 影响 | 缓解措施 |
|------|------|----------|
| GNOME 不支持 layer-shell | 部分用户不可用 | 文档说明需安装 `gnome-shell-extension-layer-shell` |
| Qt Wayland 内部冲突 | 崩溃 | layer_shell 使用独立 `wl_surface`，不依赖 QWindow |

### 6.2 ADR-002：渲染路径选择 SHM（Phase 1）+ EGL（Phase 2）

| 维度 | SHM (shared memory) | EGL (OpenGL ES) |
|------|---------------------|-----------------|
| **复杂度** | 低 — CPU 绘制像素 | 高 — GPU 纹理管线 |
| **缩放质量** | QPainter smoothScale (够用) | 硬件纹理缩放 (最优) |
| **内存** | 每窗口一份 buffer | GPU 纹理共享 |
| **适用场景** | 少量静态贴图 | 大量/高频更新 |
| **依赖** | 无额外依赖 | libEGL, libGLESv2 |

**决策：Phase 1 使用 SHM + QPainter**

### 6.3 ADR-003：截图方案

```
首选：xdg-desktop-portal (D-Bus FreeDesktop 标准)
  流程：D-Bus call → 系统截图对话框 → 返回管道/FD → 读取图片

备选：grim + slurp (wlroots 原生工具)
  $ grim -g "$(slurp -f '%x,%y %wx%h')" /tmp/pinimage_screenshot.png
  → 然后 FileSource::getImage() 加载
```

### 6.4 协议版本表

| 协议 | 版本 | 用途 |
|------|------|------|
| `wl_compositor` | 4 | 创建 surface |
| `wl_shm` | 1 | 共享内存 buffer |
| `wl_seat` | 7 | 输入事件 (pointer, keyboard) |
| `wl_data_device_manager` | 3 | 剪贴板 |
| `zwlr_layer_shell_v1` | 4 | 悬浮层管理 |
| `wl_output` | 4 | 多显示器支持 |
| `xdg-output` | 3 | 输出逻辑大小 |

---

## 7. 项目结构

```
pinimage/
├── CMakeLists.txt
├── README.md
├── docs/
│   └── architecture.md          # 本文档
├── protocols/
│   └── wlr-layer-shell-unstable-v1.xml
├── src/
│   ├── main.cpp                 # 入口
│   ├── app/
│   │   ├── application.h/cpp    # QApplication 子类，事件循环
│   │   └── config.h/cpp         # 通用配置管理
│   ├── config/
│   │   ├── keybind_manager.h/cpp  # 快捷键配置管理
│   │   ├── actions.h             # Action 枚举定义
│   │   └── keybinds.json         # 出厂默认键位配置
│   ├── core/
│   │   ├── pin_manager.h/cpp    # PinWindow 集合管理
│   │   └── pin_window.h/cpp     # 单个贴图窗口
│   ├── wayland/
│   │   ├── wayland_backend.h/cpp    # Wayland 连接 & 协议对象
│   │   ├── layer_shell.h/cpp        # zwlr_layer_shell_v1 封装
│   │   └── shm_buffer.h/cpp         # wl_shm 共享内存 buffer
│   ├── input/
│   │   └── input_handler.h/cpp      # 拖拽/缩放/边缘resize检测
│   ├── render/
│   │   ├── renderer.h/cpp           # 渲染抽象接口
│   │   └── qt_renderer.h/cpp        # QPainter/QOpenGL 实现
│   └── capture/
│       ├── capture_source.h/cpp     # 抽象接口
│       ├── clipboard_source.h/cpp   # 剪贴板
│       ├── file_source.h/cpp        # 文件载入
│       └── portal_screenshot.h/cpp  # xdg-desktop-portal 截图
└── test/
    └── ...
```

### CMakeLists.txt 骨架

```cmake
cmake_minimum_required(VERSION 3.20)
project(PinImage VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED wayland-client wayland-egl)

# 生成 layer-shell 协议绑定
add_custom_command(
    OUTPUT layer-shell-protocol.c layer-shell-client-protocol.h
    COMMAND wayland-scanner client-header
        ${CMAKE_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml
        layer-shell-client-protocol.h
    COMMAND wayland-scanner private-code
        ${CMAKE_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml
        layer-shell-protocol.c
)

add_executable(pinimage ${SOURCES})
target_link_libraries(pinimage
    Qt6::Core Qt6::Gui Qt6::Widgets
    Qt6::DBus
    ${WAYLAND_LIBRARIES}
)
```

---

## 8. 快捷键系统（可配置）

快捷键不硬编码，所有键位通过配置文件驱动。`KeybindManager` 在启动时加载配置，运行时通过 `resolve(key, modifiers)` 将底层输入事件映射为 `Action`，上层逻辑只依赖 `Action` 枚举。

### 8.1 Action 枚举

所有可绑定操作定义为 `enum class Action`：

```
Action::PasteFromClipboard    // 从剪贴板粘贴
Action::OpenFile              // 打开文件对话框
Action::Screenshot            // 截图
Action::ToggleAllVisibility   // 全局隐藏/显示
Action::CloseActive           // 关闭当前活跃贴图
Action::Cancel                // 取消操作
Action::IncreaseOpacity       // 增加透明度
Action::DecreaseOpacity       // 降低透明度
Action::ZoomIn                // 放大
Action::ZoomOut               // 缩小
Action::PinWindow             // 置顶/取消置顶
Action::NextPin               // 切换到下一个贴图
Action::PrevPin               // 切换到上一个贴图
Action::ToggleClickThrough    // 切换点击穿透
```

### 8.2 配置文件格式 (JSON)

用户配置文件路径：`$XDG_CONFIG_HOME/pinimage/keybinds.json`

```json
{
  "version": 1,
  "bindings": {
    "PasteFromClipboard": ["Ctrl+V"],
    "OpenFile":           ["Ctrl+O"],
    "Screenshot":         ["Ctrl+Shift+S", "Print"],
    "ToggleAllVisibility": ["Ctrl+H"],
    "CloseActive":        ["Ctrl+W", "Escape"],
    "Cancel":             ["Escape"],
    "IncreaseOpacity":    ["Ctrl+Equal"],
    "DecreaseOpacity":    ["Ctrl+Minus"],
    "ZoomIn":             ["Ctrl+Shift+Equal"],
    "ZoomOut":            ["Ctrl+Shift+Minus"],
    "NextPin":            ["Ctrl+Tab"],
    "PrevPin":            ["Ctrl+Shift+Tab"],
    "ToggleClickThrough": ["Ctrl+T"]
  }
}
```

**设计原则：**
- 每个 Action 可绑定 **多个** 快捷键（数组），任意一个命中即触发
- 修饰键格式：`Ctrl` / `Shift` / `Alt` / `Super`，以 `+` 连接
- `Escape` / `Print` / `Tab` / `Return` / `Space` 等特殊键直接使用名称
- 若配置文件不存在或解析失败 → 使用出厂默认值（fallback）并写入新文件
- 空数组 `[]` 表示该 Action 无快捷键绑定

### 8.3 配置加载流程

```
启动
  │
  ▼
KeybindManager::load(config_path)
  │
  ├── 文件存在?
  │     ├── Yes → 解析 JSON → 校验 Action 名称合法性
  │     │         ├── OK → 存入 bindings_
  │     │         └── Error → 日志警告 → 使用 defaults_
  │     └── No  → 使用 defaults_ → save 写入默认文件
  │
  ▼
KeybindManager 就绪，供 InputHandler 查询
```

### 8.4 运行时查询

```cpp
// InputHandler 收到键盘事件后：
optional<Action> action = keybind_mgr_->resolve(sym, modifiers);
if (action.has_value()) {
    switch (*action) {
    case Action::PasteFromClipboard:
        pin_manager_->createPin(clipboard_->getImage());
        break;
    case Action::ToggleAllVisibility:
        pin_manager_->toggleAll();
        break;
    // ...
    }
}
```

### 8.5 鼠标交互（非可配置，行为固定）

鼠标交互属于直觉操作，不做配置化：

| 操作 | 效果 |
|------|------|
| 左键拖拽（窗口内部） | 移动贴图位置 |
| 滚轮 | 缩放（以鼠标位置为中心） |
| Ctrl+滚轮 | 调节透明度 |
| Shift+滚轮 | 精细缩放（步长 ×0.25） |
| 边缘 8px 拖拽 | 调整贴图大小 |
| 右键双击 | 关闭贴图 |

---

## 9. 实施路线图

| Phase | 内容 | 关键产出 |
|-------|------|----------|
| **Phase 1** | Wayland 后端：连接 compositor，创建单个无交互悬浮窗口 | 空白的 layer-shell overlay 窗口 |
| **Phase 2** | QPainter 渲染图片 + SHM buffer 管理 | 静态贴图显示 |
| **Phase 3** | 鼠标拖拽移动 + 滚轮缩放 | 可移动、可缩放的贴图 |
| **Phase 4** | 透明度调节 + 边缘 resize | 完整的单图操作 |
| **Phase 5** | PinManager 多图管理 | 同时贴多张图 |
| **Phase 6** | 剪贴板粘贴 + 文件载入 | 图片来源通路 |
| **Phase 7** | 全局隐藏/显示 + 键盘快捷键 | 完整的快捷键体系 |
| **Phase 8** | xdg-portal 截图集成 | 截图→贴图流程 |
| **Phase 9** | 测试、打包、.desktop 文件 | 可发布版本 |

---

## 10. 架构决策记录 (ADR) 索引

| ID | 标题 | 决策 | 日期 |
|----|------|------|------|
| ADR-001 | 窗口角色协议 | `zwlr_layer_shell_v1` OVERLAY | 2026-06-06 |
| ADR-002 | 渲染路径 | SHM + QPainter (Phase 1), EGL + OpenGL (Phase 2) | 2026-06-06 |
| ADR-003 | 截图方案 | xdg-desktop-portal 首选, grim 备选 | 2026-06-06 |
| ADR-004 | 构建系统 | CMake 3.20+, C++17 | 2026-06-06 |
| ADR-005 | 快捷键配置化 | JSON 文件驱动，Action 枚举解耦输入与逻辑 | 2026-06-06 |
