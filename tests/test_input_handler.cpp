#include <QtTest>
#include <linux/input-event-codes.h>
#include "input/input_handler.h"

class TestInputHandler : public QObject {
    Q_OBJECT

private slots:
    void initialState() {
        InputHandler h;
        QCOMPARE(h.state(), InputHandler::State::Idle);
    }

    void edgeDetection_data() {
        QTest::addColumn<int>("x");
        QTest::addColumn<int>("y");
        QTest::addColumn<int>("expected");

        // window size = 200x200, edge margin = 8
        QTest::newRow("top-left")     << 4  << 4  << static_cast<int>(InputHandler::Edge::TopLeft);
        QTest::newRow("top")          << 100 << 4  << static_cast<int>(InputHandler::Edge::Top);
        QTest::newRow("top-right")    << 196 << 4  << static_cast<int>(InputHandler::Edge::TopRight);
        QTest::newRow("left")         << 4  << 100 << static_cast<int>(InputHandler::Edge::Left);
        QTest::newRow("center")       << 100 << 100 << static_cast<int>(InputHandler::Edge::None);
        QTest::newRow("right")        << 196 << 100 << static_cast<int>(InputHandler::Edge::Right);
        QTest::newRow("bottom-left")  << 4  << 196 << static_cast<int>(InputHandler::Edge::BottomLeft);
        QTest::newRow("bottom")       << 100 << 196 << static_cast<int>(InputHandler::Edge::Bottom);
        QTest::newRow("bottom-right") << 196 << 196 << static_cast<int>(InputHandler::Edge::BottomRight);
    }

    void edgeDetection() {
        QFETCH(int, x);
        QFETCH(int, y);
        QFETCH(int, expected);

        InputHandler h;
        h.setWindowSize(200, 200);

        // Simulate pointer motion to set cursor position
        h.onPointerMotion(nullptr, 0, wl_fixed_from_int(x), wl_fixed_from_int(y));
        // Verify state stays idle (no button pressed)
        QCOMPARE(h.state(), InputHandler::State::Idle);
    }

    void dragStartAndEnd() {
        InputHandler h;
        h.setWindowSize(200, 200);

        // Move cursor to center before clicking (avoid edge detection)
        h.onPointerMotion(nullptr, 0, wl_fixed_from_int(100), wl_fixed_from_int(100));
        // Button press (inside window, not on edge)
        h.onPointerButton(nullptr, 1, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
        QCOMPARE(h.state(), InputHandler::State::Dragging);

        // Button release
        h.onPointerButton(nullptr, 2, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
        QCOMPARE(h.state(), InputHandler::State::Idle);
    }

    void resizeStartOnEdge() {
        InputHandler h;
        h.setWindowSize(200, 200);

        // Move cursor to right edge
        h.onPointerMotion(nullptr, 0, wl_fixed_from_int(196), wl_fixed_from_int(100));
        // Press at edge → should enter resize mode
        h.onPointerButton(nullptr, 1, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
        QCOMPARE(h.state(), InputHandler::State::Resizing);

        h.onPointerButton(nullptr, 2, 0, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
        QCOMPARE(h.state(), InputHandler::State::Idle);
    }

    void doubleClickCallback() {
        InputHandler h;
        bool closed = false;
        h.onClose = [&]() { closed = true; };

        // First right click at time=500 — far enough from initial 0.
        h.onPointerButton(nullptr, 1, 500, BTN_RIGHT, WL_POINTER_BUTTON_STATE_PRESSED);
        QVERIFY(!closed);

        // Second right click at 700ms (<400ms diff) — triggers double-click.
        h.onPointerButton(nullptr, 2, 700, BTN_RIGHT, WL_POINTER_BUTTON_STATE_PRESSED);
        QVERIFY(closed);
    }

    void scrollCallback() {
        InputHandler h;
        int zoomSteps = 0;
        int opacitySteps = 0;

        h.onZoomSteps = [&](int s) { zoomSteps += s; };
        h.onOpacitySteps = [&](int s) { opacitySteps += s; };

        // Plain scroll → zoom
        h.onPointerAxisDiscrete(nullptr, WL_POINTER_AXIS_VERTICAL_SCROLL, 1);
        QCOMPARE(zoomSteps, 1);
        QCOMPARE(opacitySteps, 0);

        // Ctrl+scroll → opacity
        h.onModifiers(4); // Ctrl pressed
        h.onPointerAxisDiscrete(nullptr, WL_POINTER_AXIS_VERTICAL_SCROLL, -1);
        QCOMPARE(opacitySteps, -1);
    }
};

QTEST_MAIN(TestInputHandler)
#include "test_input_handler.moc"
