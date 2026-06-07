# PinImage 重构计划

> 目标：减少技术债务，提升可维护性，为后续功能铺路。不改变外部行为。

---

## 1. 问题陈述

当前代码库 (~1522 行 C++) 经过多轮快速迭代，积累以下技术债务：

| # | 问题 | 影响 |
|---|------|------|
| 1 | **main.cpp 职责过重** (137行) — 同时承担 daemon 启动、Wayland 连接、PinManager/Clipboard/Grabber/Tray 初始化 | 新功能接入点混乱，启动流程难以测试 |
| 2 | **pin_window.cpp 中 static 回调冗长** (274行) — 11 个 static 函数占据 80 行，大部分是空桩（keymap, enter, leave 等），仅 lscConfigure/lscClosed 有效 | 代码噪音大，逻辑分散 |
| 3 | **4 文件各自 `#define namespace shell_namespace` + `#include layer-shell`** | 重复代码，修改需同步多处 |
| 4 | **pin_manager 用 public 成员暴露内部** — `modsDepressed_`, `grabber_`, `clipboard_` 公开给 static 回调访问 | 破坏封装，调用方可直接修改内部状态 |
| 5 | **ClipboardManager::gOffers 是文件作用域 `static QHash`** — 不是实例成员 | 无法对 ClipboardManager 做单元测试，多实例不安全 |
| 6 | **WaylandBackend::dispatch() 与 `wl_display_roundtrip` 共用 fd** — QSocketNotifier 和同步 roundtrip 可能竞态 `wl_display_prepare_read` | 潜在的协议错误和事件丢失 |
| 7 | **无测试覆盖** — 所有验证依赖手动 GUI 操作 | 回归风险高，重构缺乏安全网 |

---

## 2. 方案

分 5 个 commit 逐步重构，每个 commit 保持代码可编译可运行。

### Commit 1: 消除重复的 layer-shell 头文件包含

**问题**: 4 个文件各自写 `#define namespace` → `#include` → `#undef namespace`

**方案**: 创建 `src/wayland/layer_shell_protocol.h` 统一封装：

```cpp
// layer_shell_protocol.h — 唯一的 layer-shell 协议入口
#pragma once
#define namespace shell_namespace
extern "C" {
#include "layer-shell-client-protocol.h"
}
#undef namespace
```

- 修改 `wayland_backend.h`, `pin_window.cpp`, `pin_manager.cpp`, `keyboard_grabber.cpp` — 用 `#include "wayland/layer_shell_protocol.h"` 替换
- 行为不变，纯头文件整理

### Commit 2: ClipboardManager 全局变量重构 + 移除非实例状态

**问题**: `gOffers` 是文件作用域 `static QHash`，`receiveOffer()` 被 static 回调直接修改

**方案**:
- `gOffers` 移为 `ClipboardManager` 的实例成员 `QHash<wl_data_offer*, OfferState> offers_`
- 将 `cdmDataOffer`, `cdmSelection`, `offerOffer` 三个 static 回调改为通过 `data` 指针找到 `ClipboardManager*` 来访问 `offers_`
- `offerOffer` 回调当前把 `data` 当作 unused — 改为传入 `ClipboardManager*`

这使 ClipboardManager 可独立实例化和测试。

### Commit 3: PinManager 封装 + KeyboardGrabber 解耦

**问题**: `modsDepressed_`, `grabber_`, `clipboard_` 是 public 成员

**方案**:
- 添加 setter 方法: `setGrabber(KeyboardGrabber*)`, `setClipboard(ClipboardManager*)`
- `modsDepressed_` → `setModifiers(uint32_t)` + `modifiers()`
- Static 回调改用这些 setter 而非直接访问成员
- `grabber_`, `clipboard_` 移为 private

**PinWindow 回调清理**:
- `pin_window.cpp` 中的 `PinWindowCallbacks` 结构体和 `kPtrListener`/`kKbdListener` 表格从未使用（`PinWindow::activate()` 是死代码）
- 删除 `PinWindowCallbacks`, `kPtrListener`, `kKbdListener`, `ptrEnter~ptrAxisRelDir` 和 `kbdKeymap~kbdRepeat` 共 20+ 行死代码
- 保留 `kLayerListener`（lscConfigure/lscClosed）— 这是唯一实际使用的

### Commit 4: WaylandBackend 事件调度修复 + main.cpp Application 类提取

**问题 A**: `dispatch()` 调用 `wl_display_prepare_read` 但 `roundtrip()` 内部也调用，可能 conflict

**方案 A**: 
- `dispatch()` 改为仅做 `wl_display_dispatch_pending` + `wl_display_flush`，不调用 `prepare_read`
- 添加专用 `readAndDispatch()` 方法供 QSocketNotifier 使用（包含 prepare_read + read_events + dispatch_pending）
- `roundtrip()` 保持不变（libwayland 内部正确使用 prepare_read）
- 这消除两个路径的 `prepare_read` 竞态

**问题 B**: main.cpp 承担过多初始化

**方案 B**: 创建 `src/app/application.h/cpp` — `PinImageApp` 类：
```
class PinImageApp : public QApplication {
    WaylandBackend backend_;
    PinManager    pinMgr_;
    KeyboardGrabber grabber_;
    ClipboardManager clipboard_;
    TrayManager   tray_;
    SignalHandler sigHandler_;
    QLockFile     lockFile_;
public:
    PinImageApp(int& argc, char** argv);
    int run();  // calls exec()
};
```
- main.cpp 缩减为 ~15 行（解析 --daemon, 创建 PinImageApp, 调用 run()）

### Commit 5: 引入 QtTest 基础测试

**方案**: 
- 添加 `tests/` 目录和 `CMakeLists.txt`
- 测试目标: `ShmBuffer`（move 语义，init/destroy 周期），`InputHandler`（状态机，边缘检测），`QtRenderer`（空图像、缩放）
- 第一个测试从 `ShmBuffer` 开始 — 无 Wayland 依赖，可纯内存测试
- 测试不依赖真实的 Wayland compositor — ShmBuffer 的 `init()` 会被 mock 或接受 null `wl_shm*` 做 alloc 测试

---

## 3. Commit 清单

| # | Commit 标题 | 范围 | 风险 |
|---|------------|------|------|
| 1 | Consolidate layer-shell protocol header | 4 文件，~20 行变更 | 极低 |
| 2 | Make ClipboardManager offers an instance member | clipboard_manager.h/cpp | 低 |
| 3 | Encapsulate PinManager internals + remove dead PinWindow callbacks | pin_manager.h/cpp, pin_window.h/cpp | 中 |
| 4 | Fix Wayland dispatch race + extract Application class | wayland_backend.cpp, main.cpp, 新增 app/application | 中 |
| 5 | Add QtTest scaffold + ShmBuffer tests | 新增 tests/, CMakeLists | 低 |

---

## 4. 设计决策

| 决策 | 选择 | 理由 |
|------|------|------|
| 测试框架 | QtTest | 无外部依赖，与 Qt 项目风格一致 |
| Application 类 | 继承 QApplication | 集中管理生命周期，main.cpp 极简化 |
| layer-shell 头文件 | 单个包装头文件 | 避免引入新库，最小改动 |
| WaylandBackend dispatch 修复 | 拆分 readAndDispatch / dispatch | 保持向后兼容，不改变 QSocketNotifier 语义 |
| 死代码 (kPtrListener 等) | 直接删除 | 从未被调用，保留反而误导 |
| 重构粒 | 中等 | 每个 commit 解决一个横切关注点 |

---

## 5. 测试决策

- **测试原则**: 只测外部行为（输入→输出），不测内部实现
- **首批覆盖**: `ShmBuffer`（生命周期、move 语义）、`InputHandler`（状态转换、边缘检测）
- **不测**: 依赖真实 Wayland compositor 的类（WaylandBackend, PinWindow, KeyboardGrabber）— 需要 mock wl_display，超出本次范围
- **前例**: Qt 项目社区标准 `tests/` 目录 + `QVERIFY` / `QCOMPARE` 宏

---

## 6. 不在此次范围

- 添加新功能（拖放、截图、快捷键配置）
- GNOME 兼容性
- 性能优化（buffer pool、零拷贝渲染）
- CI/CD pipeline
- Hyprland global-shortcuts 协议注册

---

## 7. 验证

每次 commit 后：
```bash
cmake --build build && ./build/pinimage /usr/share/pixmaps/archlinux-logo.png
```
验证：贴图显示、拖拽移动、滚轮缩放、Ctrl+Alt+V 粘贴、托盘菜单均正常工作。

---

> 日期: 2026-06-07 | 基于代码审查生成
