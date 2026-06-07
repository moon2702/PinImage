# PinImage 桌面化方案

> 从 CLI 工具演进为完整的 Wayland 桌面应用

---

## 1. 背景

当前 PinImage (v0.4) 的局限：

| 问题 | 现状 |
|------|------|
| 启动方式 | 必须从终端运行 |
| 全局快捷键 | `Ctrl+Alt+V` 只在贴图窗口有焦点时生效 |
| 系统托盘 | 无 |
| 应用启动器 | 无 .desktop 文件 |
| 拖放贴图 | 不支持 |
| 快捷键配置 | 硬编码在代码中 |
| 事件循环 | 手动 `while(running)` 轮询 |

---

## 2. 目标架构

```
┌───────────────────────────────────────────────────────┐
│                    PinImage Daemon                     │
│                                                       │
│  ┌─────────────┐  ┌──────────────┐  ┌──────────────┐ │
│  │  TrayManager │  │  PinManager  │  │KeyboardGrabber│ │
│  │  QSysTrayIcon│  │  (pin 管理)   │  │ (全局热键)    │ │
│  │  - 右键菜单   │  │              │  │ EXCLUSIVE 层  │ │
│  │  - 双击粘贴   │  │              │  │ 键盘抓取      │ │
│  └──────┬───────┘  └──────┬───────┘  └──────┬───────┘ │
│         │                 │                  │         │
│         └─────────────────┼──────────────────┘         │
│                           │                            │
│                    ┌──────▼───────┐                    │
│                    │ WaylandBackend│                   │
│                    │ (wl_display)  │                   │
│                    └──────────────┘                    │
│                                                       │
│  Event loop: QApplication::exec()                      │
│  Mode: daemon (fork + setsid)                          │
│  Single instance: QLockFile                            │
└───────────────────────────────────────────────────────┘
```

---

## 3. 实施阶段

### Phase 5: 桌面应用基础（当前）

| 子任务 | 内容 | 关键文件 |
|--------|------|----------|
| 5a | `QGuiApplication` → `QApplication`，`app.exec()` 替换手动循环 | `main.cpp` |
| 5b | `--daemon` 模式，fork/setsid，QLockFile 单实例 | `main.cpp`, `daemon/signal_handler.h/cpp` |
| 5c | `QSystemTrayIcon` + 程序化 icon + 右键菜单 | `tray/tray_manager.h/cpp` |
| 5d | 隐藏 EXCLUSIVE 层表面实现全局热键 | `hotkeys/keyboard_grabber.h/cpp` |

### Phase 6: .desktop + 安装

- `data/pinimage.desktop` — 应用启动器条目
- `data/pinimage.png` — 应用图标
- CMake 安装规则

### Phase 7: Hyprland 快捷键注册

- 新增 `hyprland_global_shortcuts_manager_v1` 协议绑定
- 在 hyprland.conf 中可见，避免快捷键冲突

### Phase 8: 快捷键配置加载

- `KeybindManager` 从 `$XDG_CONFIG_HOME/pinimage/keybinds.json` 加载
- 运行时 `resolve(key, modifiers) → Action`

### Phase 9: 拖放支持

- `wl_data_device` 监听，接收文件管理器拖入的图片

---

## 4. 关键架构决策

| 决策 | 选择 | 理由 |
|------|------|------|
| 全局热键检测 | 隐藏 EXCLUSIVE 层表面 | 跨 compositor（wlroots + KDE），零额外依赖 |
| 托盘实现 | QSystemTrayIcon | 最简单，KDE/wlroots 均通过 SNI D-Bus 支持 |
| 事件循环 | `app.exec()` | Qt 标准方式，WaylandBackend 的 QSocketNotifier 已集成 |
| fork 时机 | `QApplication` 构造之前 | 必须在 `wl_display_connect()` 之前，避免 Wayland socket 损坏 |
| 目标桌面 | Hyprland（主），KDE（兼容） | wlr-layer-shell 在 GNOME 上不可用 |
| 依赖策略 | 仅 Qt 6 + wayland-client | 不引入 KF6 或第三方库 |

---

## 5. 全局热键原理

利用 `zwlr_layer_surface_v1` 的 `KEYBOARD_INTERACTIVITY_EXCLUSIVE`：

```
┌──────────────────────────────────────────────┐
│              Wayland Compositor              │
│                                              │
│  键盘焦点分配:                                 │
│                                              │
│  ┌─ 有 pin 获焦? ──Yes──► pin 的 layer_surface │
│  │                        (ON_DEMAND)        │
│  └─ No ──► KeyboardGrabber 的 layer_surface   │
│             (EXCLUSIVE, 1x1 隐藏)              │
│                                              │
└──────────────────────────────────────────────┘
```

1. 创建 1×1 像素的 `zwlr_layer_surface_v1`，anchor=TOP|LEFT, margin=0
2. 设置 `keyboard_interactivity = EXCLUSIVE`
3. 当没有其他窗口持有键盘焦点时，compositor 将按键路由到此表面
4. KeyboardGrabber 的 wl_keyboard 监听器检测快捷键，调用 PinManager 操作
5. 当用户点击某个 pin 时，PinManager 通知 KeyboardGrabber 切换到 `ON_DEMAND`（释放独占）
6. 当所有 pin 失焦时，切换回 `EXCLUSIVE`

---

## 6. 文件清单

| 文件 | 动作 | Phase |
|------|------|-------|
| `src/main.cpp` | 重写 | 5a/5b |
| `src/daemon/signal_handler.h/cpp` | 新增 | 5b |
| `src/tray/tray_manager.h/cpp` | 新增 | 5c |
| `src/hotkeys/keyboard_grabber.h/cpp` | 新增 | 5d |
| `src/core/pin_manager.h/cpp` | 修改 | 5d |
| `CMakeLists.txt` | 修改 | 5 |
| `data/pinimage.desktop` | 新增 | 6 |
| `data/pinimage.png` | 新增 | 6 |
| `protocols/hyprland-global-shortcuts-unstable-v1.xml` | 新增 | 7 |
| `src/hotkeys/hyprland_shortcuts.h/cpp` | 新增 | 7 |
| `src/config/keybind_manager.h/cpp` | 新增 | 8 |
| `src/config/actions.h` | 新增 | 8 |
| `src/input/drag_drop_handler.h/cpp` | 新增 | 9 |

---

## 7. 验证清单

- [ ] `./pinimage --daemon` → 后台运行，关闭终端不退出
- [ ] 系统托盘出现 pin icon，右键菜单可用
- [ ] 焦点不在任何 pin 上时，`Ctrl+Alt+V` 弹出剪贴板贴图
- [ ] `kill -TERM <pid>` → 所有贴图关闭，清理退出
- [ ] `./pinimage --daemon` 第二次 → "已在运行" 提示
- [ ] 应用启动器中可搜到 PinImage
- [ ] 从文件管理器拖图片到贴图窗口

---

> 更新日期: 2026-06-06 | 目标: Hyprland (主) / KDE (兼容)
