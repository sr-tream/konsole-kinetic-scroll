/*
 * Scrolls with a touchpad in a real Konsole window, by way of a Wayland
 * compositor made for this test.
 */

#include "Compositor.h"
#include "KineticScrollPlugin.h"

#include <MainWindow.h>
#include <ViewManager.h>
#include <profile/ProfileManager.h>
#include <session/Session.h>
#include <session/SessionController.h>
#include <terminalDisplay/TerminalDisplay.h>
#include <terminalDisplay/TerminalScrollBar.h>

#include <KAboutData>
#include <KActionCollection>
#include <KLocalizedString>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

using namespace Konsole;

class IntegrationTest : public QObject
{
    Q_OBJECT

public:
    explicit IntegrationTest(Compositor *compositor)
        : m_compositor(compositor)
    {
    }

private:
    Compositor *const m_compositor;
    KineticScrollPlugin *m_plugin = nullptr;
    QPointer<MainWindow> m_window;
    QPointer<Session> m_session;

    TerminalDisplay *display() const
    {
        return m_session->views().constFirst();
    }

    int line() const
    {
        return display()->scrollBar()->value();
    }

    bool isScrolling() const
    {
        return m_plugin->scroller()->isScrolling();
    }

    QString text() const
    {
        return m_session->getAllDisplayedText();
    }

    void run(const char *command)
    {
        m_session->sendTextToTerminal(QString::fromUtf8(command) + QLatin1Char('\r'));
    }

    /** Negative distances scroll up. */
    void drag(double distance, int count = 8)
    {
        for (int i = 0; i < count; ++i) {
            m_compositor->scroll(distance);
            QTest::qWait(8);
        }
    }

    void flick(double distance)
    {
        drag(distance);
        m_compositor->scrollStop();
    }

    void fillScrollback()
    {
        run("seq 1 5000; echo do''ne");
        QTRY_VERIFY(text().contains(QStringLiteral("done")));
        QTRY_VERIFY(line() > 4000);
        QTest::qWait(100);
    }

private Q_SLOTS:
    void init()
    {
        m_plugin = new KineticScrollPlugin(nullptr, {});
        m_window = new MainWindow();
        m_plugin->addMainWindow(m_window);
        m_window->addPlugin(m_plugin);
        m_session = m_window->createSession(ProfileManager::instance()->defaultProfile(), QString());
        m_session->setProgram(QStringLiteral("/bin/sh"));
        m_session->setArguments({QStringLiteral("/bin/sh")});
        m_window->resize(900, 600);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QTRY_VERIFY(m_compositor->hasPointer());
        QTRY_VERIFY(text().contains(QLatin1Char('$')));
        const QPoint center = display()->mapTo(m_window, display()->rect().center());
        m_compositor->enter(center.x(), center.y());
        QTRY_VERIFY(display()->underMouse());
    }

    void cleanup()
    {
        m_plugin->setEnabled(true);
        delete m_window;
        delete m_plugin;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(20);
    }

    void scrollback()
    {
        fillScrollback();
        const int bottom = line();
        drag(-10);
        QTRY_VERIFY(line() < bottom);
        QVERIFY(!isScrolling());
        m_compositor->scrollStop();
        QTRY_VERIFY(isScrolling());
        const int released = line();
        QTest::qWait(150);
        const int early = line();
        QTest::qWait(300);
        const int middle = line();
        QTRY_VERIFY(!isScrolling());
        const int end = line();
        qInfo() << "dragged" << bottom - released << "continued" << released - early << early - middle << middle - end;
        QVERIFY(released - early > 5);
        QVERIFY(early > middle);
        QVERIFY(middle >= end);
        QVERIFY(end > 0);

        flick(10);
        QTRY_VERIFY(isScrolling());
        const int down = line();
        QTRY_VERIFY(!isScrolling());
        QVERIFY(line() > down);
        QCOMPARE(m_compositor->holdGestures(), 0);
    }

    void stopsAtTheEnd()
    {
        fillScrollback();
        const int bottom = line();
        flick(-4);
        QTRY_VERIFY(isScrolling());
        QTRY_VERIFY(!isScrolling());
        QVERIFY(line() < bottom);
        flick(100);
        QTRY_COMPARE_WITH_TIMEOUT(line(), bottom, 500);
        QTRY_VERIFY_WITH_TIMEOUT(!isScrolling(), 100);
        // New output is followed again
        run("seq 1 50");
        QTRY_VERIFY(line() > bottom);
        QCOMPARE(line(), display()->scrollBar()->maximum());
    }

    void restingFingers()
    {
        fillScrollback();
        drag(-10);
        QTest::qWait(150);
        const int released = line();
        m_compositor->scrollStop();
        QTest::qWait(100);
        QVERIFY(!isScrolling());
        QCOMPARE(line(), released);
    }

    void stopping_data()
    {
        QTest::addColumn<QString>("by");
        for (const char *by : {"hold", "key", "button", "scroll", "wheel", "disabling", "closing"}) {
            QTest::newRow(by) << QString::fromLatin1(by);
        }
    }

    void stopping()
    {
        QFETCH(const QString, by);
        fillScrollback();
        flick(-20);
        QTRY_VERIFY(isScrolling());
        QTest::qWait(50);
        QVERIFY(isScrolling());
        if (by == QLatin1String("hold")) {
            QCOMPARE(m_compositor->holdGestures(), 1);
            m_compositor->hold(2);
        } else if (by == QLatin1String("key")) {
            QTest::keyClick(display(), Qt::Key_Shift);
        } else if (by == QLatin1String("button")) {
            QTest::mouseClick(display(), Qt::LeftButton);
        } else if (by == QLatin1String("scroll")) {
            m_compositor->scroll(0.5);
        } else if (by == QLatin1String("wheel")) {
            m_compositor->wheel(1);
        } else if (by == QLatin1String("disabling")) {
            m_window->actionCollection()->action(QStringLiteral("kinetic-scrolling"))->trigger();
            QVERIFY(!KineticScrollPlugin::isEnabled());
        } else {
            delete m_window;
        }
        QTRY_VERIFY_WITH_TIMEOUT(!isScrolling(), 60);
        QTRY_COMPARE(m_compositor->holdGestures(), 0);
        if (m_window) {
            const int stopped = line();
            QTest::qWait(100);
            QCOMPARE(line(), stopped);
        }
        // If the window is closed before the end of the gesture arrives, Qt does
        // not report that of the next one either
        m_compositor->scrollStop();
        QTest::qWait(50);
    }

    void disabled()
    {
        fillScrollback();
        m_plugin->setEnabled(false);
        const int bottom = line();
        flick(-10);
        QTRY_VERIFY(line() < bottom);
        QTest::qWait(100);
        QVERIFY(!isScrolling());
        m_plugin->setEnabled(true);
        flick(-10);
        QTRY_VERIFY(isScrolling());
    }

    void mouseWheel()
    {
        fillScrollback();
        const int bottom = line();
        for (int i = 0; i < 5; ++i) {
            m_compositor->wheel(-1);
            QTest::qWait(10);
        }
        QTRY_COMPARE(line(), bottom - 5 * QApplication::wheelScrollLines());
        QTest::qWait(100);
        QVERIFY(!isScrolling());
        QCOMPARE(line(), bottom - 5 * QApplication::wheelScrollLines());
    }

    void nothingToScroll()
    {
        flick(-10);
        QTest::qWait(100);
        QVERIFY(!isScrolling());
    }

    /** Programs like less get arrow keys, others mouse events. */
    void programs_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("expected");
        QTest::newRow("arrow keys") << QStringLiteral("1049") << QStringLiteral("^[[A");
        QTest::newRow("mouse") << QStringLiteral("1000;1006") << QStringLiteral("^[[<64;");
    }

    void programs()
    {
        QFETCH(const QString, mode);
        QFETCH(const QString, expected);
        run(qPrintable(QStringLiteral("stty raw -echo; printf '\\033[?%1hready'; cat -v").arg(mode)));
        QTRY_VERIFY(text().contains(QStringLiteral("ready")));
        const auto count = [&] {
            return text().remove(QLatin1Char('\n')).count(expected);
        };
        flick(-30);
        QTRY_VERIFY(isScrolling());
        const int released = count();
        QVERIFY(released > 0);
        QTRY_VERIFY(!isScrolling());
        QTest::qWait(50);
        qInfo() << "before" << released << "after" << count() - released;
        QVERIFY(count() > released);
    }

    void programExits()
    {
        run("printf '\\033[?1049hready'; sleep 0.6; printf '\\033[?1049l'; cat -v");
        QTRY_VERIFY(text().contains(QStringLiteral("ready")));
        flick(-60);
        QTRY_VERIFY(isScrolling());
        QTRY_VERIFY_WITH_TIMEOUT(m_session->isPrimaryScreen(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(!isScrolling(), 60);
    }

    /** The real program loads the plugin, and quits while scrolling. */
    void konsole()
    {
        delete m_window;
        QTRY_VERIFY(!m_compositor->hasPointer());

        QTemporaryDir plugins;
        QVERIFY(QDir(plugins.path()).mkdir(QStringLiteral("konsoleplugins")));
        QVERIFY(QFile::link(QStringLiteral(PLUGIN_FILE), plugins.filePath(QStringLiteral("konsoleplugins/konsole_kineticscrollplugin.so"))));
        QProcess konsole;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("QT_PLUGIN_PATH"), plugins.path());
        konsole.setProcessEnvironment(environment);
        konsole.setProcessChannelMode(QProcess::ForwardedChannels);
        konsole.start(QStringLiteral("konsole"), {QStringLiteral("--separate"), QStringLiteral("-e"), QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("seq 1 5000; until [ -e \"$QT_PLUGIN_PATH/quit\" ]; do sleep 0.1; done")});
        QVERIFY(konsole.waitForStarted());
        QTRY_VERIFY(m_compositor->hasPointer());
        QTest::qWait(500);
        m_compositor->enter(200, 200);
        flick(-30);
        // The gesture is requested only while scrolling
        QTRY_COMPARE(m_compositor->holdGestures(), 1);
        QFile quit(plugins.filePath(QStringLiteral("quit")));
        QVERIFY(quit.open(QIODevice::WriteOnly));
        QTest::qWait(50);
        QCOMPARE(m_compositor->holdGestures(), 1);
        QTRY_COMPARE(konsole.state(), QProcess::NotRunning);
        QCOMPARE(konsole.exitStatus(), QProcess::NormalExit);
        QCOMPARE(konsole.exitCode(), 0);
    }
};

int main(int argc, char **argv)
{
    // Neither configuration, compositor nor session bus of the user are touched
    QTemporaryDir home;
    if (!home.isValid()) {
        return 1;
    }
    qputenv("HOME", home.path().toLocal8Bit());
    qputenv("XDG_RUNTIME_DIR", home.path().toLocal8Bit());
    for (const char *variable : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME", "WAYLAND_SOCKET", "DISPLAY", "TMUX"}) {
        qunsetenv(variable);
    }
    qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
    qputenv("SHELL", "/bin/sh");
    qputenv("PS1", "$ ");
    qputenv("ENV", "");

    Compositor compositor;
    qputenv("WAYLAND_DISPLAY", compositor.socketName().c_str());
    qputenv("QT_QPA_PLATFORM", "wayland");
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    qputenv("QT_WAYLAND_CLIENT_BUFFER_INTEGRATION", "shm");

    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("konsole");
    KAboutData::setApplicationData(KAboutData(QStringLiteral("konsole"), QStringLiteral("Konsole"), QStringLiteral("0")));

    IntegrationTest test(&compositor);
    return QTest::qExec(&test, argc, argv);
}

#include "IntegrationTest.moc"
