#include "Kinetics.h"

#include <QTest>

class KineticsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void velocity()
    {
        VelocityTracker tracker;
        for (int time = 0; time <= 60; time += 10) {
            tracker.add(1000 + time, time, QPoint(-120, -10));
        }
        QCOMPARE(tracker.velocity(1065, 65), QPointF(-12000, -1000));
        tracker.clear();
        QCOMPARE(tracker.velocity(1065, 65), QPointF());
    }

    void onlyTheEndCounts()
    {
        VelocityTracker tracker;
        for (int time = 0; time < 500; time += 10) {
            tracker.add(time, time, QPoint(1200, 100));
        }
        for (int time = 500; time <= 700; time += 10) {
            tracker.add(time, time, QPoint(12, 1));
        }
        QCOMPARE(tracker.velocity(700, 700), QPointF(1200, 100));
    }

    void restingFingers()
    {
        VelocityTracker tracker;
        for (int time = 0; time <= 60; time += 10) {
            tracker.add(time, time, QPoint(120, 10));
        }
        QVERIFY(!tracker.velocity(110, 110).isNull());
        QVERIFY(tracker.velocity(111, 60).isNull());
        // A release that has the time of the last movement
        QVERIFY(tracker.velocity(60, 111).isNull());
    }

    void changeOfDirection()
    {
        VelocityTracker tracker;
        tracker.add(0, 0, QPoint(1200, 100));
        tracker.add(10, 10, QPoint(1200, 100));
        tracker.add(20, 20, QPoint(-120, -10));
        QVERIFY(tracker.velocity(20, 20).isNull());
        tracker.add(30, 30, QPoint(-120, -10));
        QCOMPARE(tracker.velocity(30, 30), QPointF(-12000, -1000));
    }

    void tooShort()
    {
        VelocityTracker tracker;
        tracker.add(0, 0, QPoint(120, 10));
        QVERIFY(tracker.velocity(0, 0).isNull());
        tracker.add(1, 1, QPoint(120, 10));
        QVERIFY(tracker.velocity(1, 1).isNull());
    }

    void fling()
    {
        Fling fling(QPointF(-12000, -1000), 325);
        QVERIFY(fling.isValid());
        QPoint sum;
        int previous = 0;
        double time = 0;
        for (; !fling.isFinished(time); time += 16) {
            const QPoint delta = fling.advance(time);
            QVERIFY(delta.x() <= 0);
            // An angle never comes without pixels
            QCOMPARE(delta.x() == 0, delta.y() == 0);
            sum += delta;
            if (time == 160 || time == 480) {
                QVERIFY(previous == 0 || delta.x() > previous);
                previous = delta.x();
            }
        }
        sum += fling.advance(time);
        QVERIFY(time > 1000 && time < 1500);
        // v * T, without the part below the final velocity
        QVERIFY2(qAbs(sum.x() + 3822) <= 12, qPrintable(QString::number(sum.x())));
        QVERIFY(qAbs(sum.y() + 318) <= 1);
        QCOMPARE(fling.advance(time + 1000), QPoint());
    }

    void withoutPixels()
    {
        Fling fling(QPointF(6000, 0), 325);
        const QPoint delta = fling.advance(100);
        QVERIFY(delta.x() > 0);
        QCOMPARE(delta.y(), 0);
    }

    void limits()
    {
        QVERIFY(!Fling().isValid());
        QVERIFY(!Fling(QPointF(1000, 83), 325).isValid());
        QVERIFY(Fling(QPointF(1e9, 1e8), 325).advance(1e6).x() <= 40000 * 0.325);
    }
};

QTEST_GUILESS_MAIN(KineticsTest)

#include "KineticsTest.moc"
