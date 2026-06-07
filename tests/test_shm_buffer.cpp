#include <QtTest>
#include "wayland/shm_buffer.h"

class TestShmBuffer : public QObject {
    Q_OBJECT

private slots:
    void defaultConstructed() {
        ShmBuffer buf;
        QCOMPARE(buf.width(), 0);
        QCOMPARE(buf.height(), 0);
        QVERIFY(buf.data() == nullptr);
        QVERIFY(buf.buffer() == nullptr);
    }

    void moveSemantics() {
        ShmBuffer a;
        // Can't call init() without real wl_shm, but move semantics
        // should work even on default-constructed instances.
        ShmBuffer b(std::move(a));
        QCOMPARE(b.width(), 0);
        QCOMPARE(a.buffer(), nullptr); // a was moved from

        ShmBuffer c;
        c = std::move(b);
        QCOMPARE(c.width(), 0);
        QCOMPARE(b.buffer(), nullptr);
    }

    void doubleDestroy() {
        // Destroy on default-constructed should be safe.
        ShmBuffer buf;
        buf.destroy();
        buf.destroy(); // double destroy must be idempotent
    }

};

QTEST_MAIN(TestShmBuffer)
#include "test_shm_buffer.moc"
