#include "robotcontrolwindow.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFontDatabase>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QQueue>
#include <QSettings>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest/QtTest>

class FakeRobotTransport : public RobotTransport
{
    Q_OBJECT

public:
    explicit FakeRobotTransport(QObject* parent = nullptr) : RobotTransport(parent) {}

    QVector<SerialPortEntry> ports = {
        { QStringLiteral("COM1"), QStringLiteral("Communications Port") },
        { QStringLiteral("COM5"), QStringLiteral("USB-SERIAL CH340") },
    };
    bool openShouldSucceed = true;
    bool openFlag = false;
    char failWriteChar = '\0';
    QString currentPort;
    qint32 currentBaud = 0;
    QByteArray written;
    QQueue<QByteArray> rxLines;
    QString lastError = QStringLiteral("Device unplugged");

    QVector<SerialPortEntry> availablePorts() const override { return ports; }

    bool open(const QString& portName, qint32 baudRate) override
    {
        if (!openShouldSucceed) return false;
        openFlag = true;
        currentPort = portName;
        currentBaud = baudRate;
        return true;
    }

    void close() override { openFlag = false; }
    bool isOpen() const override { return openFlag; }
    QString portName() const override { return currentPort; }
    qint64 bytesToWrite() const override { return 0; }

    qint64 write(const char* data, qint64 len) override
    {
        if (!openFlag) return -1;
        if (failWriteChar != '\0' && len > 0 && data[0] == failWriteChar) {
            failWriteChar = '\0';
            lastError = QStringLiteral("Simulated write failure");
            return -1;
        }
        written.append(data, static_cast<int>(len));
        return len;
    }

    bool flush() override { return openFlag; }
    bool canReadLine() const override { return !rxLines.isEmpty(); }
    QByteArray readLine() override { return rxLines.isEmpty() ? QByteArray() : rxLines.dequeue(); }
    QString errorString() const override { return lastError; }

    void injectLine(const QByteArray& line)
    {
        rxLines.enqueue(line + "\r\n");
        emit readyRead();
    }

    void injectError(QSerialPort::SerialPortError err = QSerialPort::ResourceError,
                     const QString& msg = QStringLiteral("USB cable unplugged"))
    {
        lastError = msg;
        emit errorOccurred(err);
    }
};

static RobotControlWindow::Timings fastTimings()
{
    RobotControlWindow::Timings t;
    t.bootWaitMs = 35;
    t.handshakeTimeoutMs = 90;
    t.saveTimeoutMs = 90;
    t.cancelTimeoutMs = 90;
    t.repeatIntervalMs = 30;
    return t;
}

static QPushButton* findVisibleButton(QWidget& w, const QString& needle)
{
    for (auto* b : w.findChildren<QPushButton*>()) {
        if (b->isVisible() && b->text().contains(needle)) return b;
    }
    return nullptr;
}

static void connectFakeRobot(RobotControlWindow& w, FakeRobotTransport& tr)
{
    auto* stack = w.findChild<QStackedWidget*>();
    auto* connectBtn = findVisibleButton(w, QStringLiteral("Connect Robot"));
    QVERIFY(connectBtn != nullptr);
    tr.written.clear();
    QTest::mouseClick(connectBtn, Qt::LeftButton);
    QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
    QVERIFY(tr.written.contains('?'));
    tr.injectLine("ROBOT_DUAL_V3");
    QTRY_COMPARE(stack->currentIndex(), 1);
    QCOMPARE(w.linkState(), RobotControlWindow::LinkState::Ready);
}

class RegressionSuite : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        for (const char* weight : {"Regular", "Medium", "SemiBold", "Bold"}) {
            QVERIFY(QFontDatabase::addApplicationFont(
                        QStringLiteral(":/fonts/BeVietnamPro-%1.ttf").arg(weight)) >= 0);
        }
    }

    // Offline simulation navigates all four screens and uses accurate status wording
    void test00_offlineModeFourScreensAndLabels()
    {
        RobotControlWindow w(true, nullptr, fastTimings(), QString());
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));

        auto* stack = w.findChild<QStackedWidget*>();
        QCOMPARE(stack->count(), 4);
        QCOMPARE(stack->currentIndex(), 0);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
        QTRY_COMPARE(stack->currentIndex(), 1);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Start Driving")), Qt::LeftButton);
        QCOMPARE(stack->currentIndex(), 2);

        bool hasCommandHeader = false;
        for (auto* l : w.findChildren<QLabel*>()) {
            if (l->text() == QStringLiteral("Active Command")) hasCommandHeader = true;
            QVERIFY(!l->text().contains(QStringLiteral("Robot is moving")));
        }
        QVERIFY(hasCommandHeader);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Switch Mode")), Qt::LeftButton);
        QCOMPARE(stack->currentIndex(), 1);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QCOMPARE(stack->currentIndex(), 3);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
        QSignalSpy spy(&w, &RobotControlWindow::commandSent);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        QTRY_COMPARE(w.autoState(), RobotControlWindow::AutoState::Saved);

        spy.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Disconnect USB")), Qt::LeftButton);
        QCOMPARE(spy.count(), 0);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Verified")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Finish")), Qt::LeftButton);

        bool hasHonestProgress = false;
        for (auto* l : w.findChildren<QLabel*>()) {
            if (l->text() == QStringLiteral("5 / 5 setup steps complete")) hasHonestProgress = true;
            QVERIFY(!l->text().contains(QStringLiteral("Robot is running autonomously")));
        }
        QVERIFY(hasHonestProgress);
    }

    // Stale IDLE and ROBOT_DUAL_V3 after cancel never clear unverified state or auto-unlock Manual
    void test01_staleIdleAndRobotDualV3NeverClearAutoState()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        auto* stack = w.findChild<QStackedWidget*>();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        tr->injectLine("PIN_READY");
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Saved);

        tr->written.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Cancel (X) and Back")), Qt::LeftButton);
        QCOMPARE(tr->written, QByteArray("X"));
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::CancelRequested);

        tr->injectLine("IDLE");
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::CancelResponded);
        QVERIFY(w.hasUnverifiedAuto());
        QCOMPARE(stack->currentIndex(), 1);

        tr->injectLine("ROBOT_DUAL_V3");
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::CancelResponded);
        QVERIFY(w.hasUnverifiedAuto());

        auto* driveBtn = findVisibleButton(w, QStringLiteral("Start Driving"));
        QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());

        auto* confirmBtn = findVisibleButton(w, QStringLiteral("Confirm Physical Safety"));
        QVERIFY(confirmBtn != nullptr);
        QTest::mouseClick(confirmBtn, Qt::LeftButton);
        QVERIFY(w.operatorSafetyConfirmed());
        QVERIFY(driveBtn->isEnabled());
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::CancelResponded);
        QVERIFY(w.hasUnverifiedAuto());
    }

    // Timeout waiting for PIN_READY transitions to Unverified, never back to NotSaved
    void test02_saveAutoLostPinReadyStaysUnverified()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
        tr->written.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        QCOMPARE(tr->written, QByteArray("B"));
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::SavePending);

        QTRY_COMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
        QVERIFY(w.hasUnverifiedAuto());
        QVERIFY(findVisibleButton(w, QStringLiteral("Cancel (X) and Back")) != nullptr);
    }

    // Timeout followed by disconnect keeps Unverified state and warns on ConnectPage
    void test03_saveAutoTimeoutThenDisconnectKeepsWarning()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        auto* stack = w.findChild<QStackedWidget*>();
        auto* status = w.findChild<QLabel*>("status");
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        QTRY_COMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        tr->injectError(QSerialPort::ResourceError, QStringLiteral("Cable dropped"));
        QVERIFY(!tr->isOpen());
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Cancel (X) and Back")), Qt::LeftButton);
        QCOMPARE(stack->currentIndex(), 0);
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
        QVERIFY(status->text().contains(QStringLiteral("Cannot send cancel command")));
    }

    // Write failure on recovery 'X' preserves error status and keeps user on ConnectPage
    void test04_reconnectWriteXFailurePreservesErrorAndBlocksModePage()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        auto* stack = w.findChild<QStackedWidget*>();
        auto* status = w.findChild<QLabel*>("status");

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        QTRY_COMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
        tr->injectError(QSerialPort::ResourceError, QStringLiteral("Cable dropped"));
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Cancel (X) and Back")), Qt::LeftButton);
        QCOMPARE(stack->currentIndex(), 0);

        tr->failWriteChar = 'X';
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
        QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
        tr->injectLine("ROBOT_DUAL_V3");

        QCOMPARE(w.linkState(), RobotControlWindow::LinkState::Disconnected);
        QVERIFY(!tr->isOpen());
        QCOMPARE(stack->currentIndex(), 0);
        QVERIFY(status->text().contains(QStringLiteral("Failed to send command")));
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
    }

    // Handshake ignores premature BootWait replies, handles timeout, and recovers cleanly
    void test05_handshakeIgnoresBootWaitAndHandlesTimeoutAndRetry()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));

        auto* stack = w.findChild<QStackedWidget*>();
        auto* pill = w.findChild<QLabel*>("pill");

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
        QCOMPARE(tr->currentPort, QStringLiteral("COM5"));
        QCOMPARE(w.linkState(), RobotControlWindow::LinkState::BootWait);

        tr->injectLine("ROBOT_DUAL_V3");
        QCOMPARE(w.linkState(), RobotControlWindow::LinkState::BootWait);
        QCOMPARE(stack->currentIndex(), 0);

        QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
        QVERIFY(tr->written.contains('?'));
        QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::Disconnected);
        QVERIFY(!tr->isOpen());
        QVERIFY(pill->text().contains(QStringLiteral("Disconnected")));

        tr->injectLine("ROBOT_DUAL_V3");
        QCOMPARE(w.linkState(), RobotControlWindow::LinkState::Disconnected);

        connectFakeRobot(w, *tr);
    }

    // Unexpected IDLE while holding Up locks Manual until key release and deliberate resume
    void test06_09_idleWhileHoldingUpLocksManualUntilReleaseAndReenable()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Start Driving")), Qt::LeftButton);
        auto* upBtn = w.findChild<QPushButton*>("up");
        QVERIFY(upBtn->isEnabled());

        QTest::keyPress(&w, Qt::Key_Space);
        QVERIFY(!upBtn->isEnabled());

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Resume Driving")), Qt::LeftButton);
        QVERIFY(upBtn->isEnabled());

        tr->written.clear();
        QTest::keyPress(&w, Qt::Key_Up);
        QCOMPARE(tr->written, QByteArray("U"));
        QTRY_VERIFY(tr->written.count('U') >= 2);

        tr->written.clear();
        tr->injectLine("IDLE");
        QVERIFY(!upBtn->isEnabled());
        QTest::qWait(80);
        QCOMPARE(tr->written, QByteArray());

        tr->written.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Resume Driving")), Qt::LeftButton);
        QCOMPARE(tr->written, QByteArray("M"));
        tr->written.clear();
        QTest::keyPress(&w, Qt::Key_Up);
        QTest::qWait(60);
        QCOMPARE(tr->written, QByteArray());

        QTest::keyRelease(&w, Qt::Key_Up);
        tr->written.clear();
        QTest::keyPress(&w, Qt::Key_Up);
        QCOMPARE(tr->written, QByteArray("U"));
        QTest::keyRelease(&w, Qt::Key_Up);
    }

    // Consecutive IDLE replies keep Manual locked without emitting M/U/X
    void test07_multipleConsecutiveIdles()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Start Driving")), Qt::LeftButton);
        auto* upBtn = w.findChild<QPushButton*>("up");
        QVERIFY(upBtn->isEnabled());

        tr->written.clear();
        tr->injectLine("IDLE");
        tr->injectLine("IDLE");
        tr->injectLine("IDLE");
        QVERIFY(!upBtn->isEnabled());
        QTest::qWait(70);
        QCOMPARE(tr->written, QByteArray());
    }

    // Overlapping keys, Space STOP, focus loss, and window close never auto-resume driving
    void test08_stopFocusLossOverlappingKeysAndClose()
    {
        QTemporaryDir dir;
        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("state.ini")));
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        connectFakeRobot(w, *tr);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Start Driving")), Qt::LeftButton);
        auto* upBtn = w.findChild<QPushButton*>("up");

        tr->written.clear();
        QTest::keyPress(&w, Qt::Key_Up);
        QCOMPARE(tr->written, QByteArray("U"));
        tr->written.clear();
        QTest::keyPress(&w, Qt::Key_Left);
        QCOMPARE(tr->written, QByteArray("S"));
        QTest::keyRelease(&w, Qt::Key_Up);
        QTest::keyRelease(&w, Qt::Key_Left);

        tr->written.clear();
        QTest::keyPress(&w, Qt::Key_Space);
        QCOMPARE(tr->written, QByteArray("X"));
        QVERIFY(!upBtn->isEnabled());

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Resume Driving")), Qt::LeftButton);
        QTest::keyPress(&w, Qt::Key_Down);
        tr->written.clear();
        QEvent deact(QEvent::WindowDeactivate);
        QCoreApplication::sendEvent(&w, &deact);
        QCOMPARE(tr->written, QByteArray("X"));
        QVERIFY(!upBtn->isEnabled());
        QTest::qWait(70);
        QCOMPARE(tr->written, QByteArray("X"));

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Resume Driving")), Qt::LeftButton);
        tr->written.clear();
        QEvent closeEv(QEvent::Close);
        QCoreApplication::sendEvent(&w, &closeEv);
        QCOMPARE(tr->written, QByteArray("X"));
        QVERIFY(!upBtn->isEnabled());
    }

    // Intentional USB disconnect and app close while Auto is Saved never send 'X'
    void test10_properAutoUnplugPreservesEeprom()
    {
        {
            QTemporaryDir dir;
            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("a.ini")));
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));
            connectFakeRobot(w, *tr);

            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
            tr->injectLine("PIN_READY");
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Saved);

            tr->written.clear();
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Disconnect USB")), Qt::LeftButton);
            QVERIFY(!tr->isOpen());
            QCOMPARE(tr->written, QByteArray());
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Verified")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Finish")), Qt::LeftButton);
        }

        {
            QTemporaryDir dir;
            auto* tr = new FakeRobotTransport();
            {
                RobotControlWindow w(false, tr, fastTimings(), dir.filePath(QStringLiteral("b.ini")));
                w.resize(1000, 680);
                w.show();
                QVERIFY(QTest::qWaitForWindowActive(&w));
                connectFakeRobot(w, *tr);

                QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
                QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
                QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
                tr->injectLine("PIN_READY");

                tr->written.clear();
                tr->setParent(nullptr);
            }
            QCOMPARE(tr->written, QByteArray());
            delete tr;
        }
    }

    // Restarting after an unverified Auto attempt retains the warning and locks Manual
    void test11_appRestartRetainsUnverifiedAutoWarningAndLocksManual()
    {
        QTemporaryDir dir;
        const QString stateFile = dir.filePath(QStringLiteral("persist.ini"));

        {
            auto* tr1 = new FakeRobotTransport();
            RobotControlWindow w1(false, tr1, fastTimings(), stateFile);
            w1.resize(1000, 680);
            w1.show();
            QVERIFY(QTest::qWaitForWindowActive(&w1));
            connectFakeRobot(w1, *tr1);

            QTest::mouseClick(findVisibleButton(w1, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w1, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w1, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
            QTRY_COMPARE(w1.autoState(), RobotControlWindow::AutoState::Unverified);
        }

        {
            auto* tr2 = new FakeRobotTransport();
            RobotControlWindow w2(false, tr2, fastTimings(), stateFile);
            w2.resize(1000, 680);
            w2.show();
            QVERIFY(QTest::qWaitForWindowActive(&w2));

            QCOMPARE(w2.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(w2.hasUnverifiedAuto());

            auto* stack = w2.findChild<QStackedWidget*>();
            QTest::mouseClick(findVisibleButton(w2, QStringLiteral("Connect Robot")), Qt::LeftButton);
            QTRY_COMPARE(w2.linkState(), RobotControlWindow::LinkState::HandshakeWait);
            tr2->written.clear();
            tr2->injectLine("ROBOT_DUAL_V3");
            QTRY_COMPARE(stack->currentIndex(), 1);
            QCOMPARE(tr2->written, QByteArray("X"));
            QCOMPARE(w2.autoState(), RobotControlWindow::AutoState::CancelRequested);

            auto* driveBtn = findVisibleButton(w2, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());

            tr2->injectLine("IDLE");
            QCOMPARE(w2.autoState(), RobotControlWindow::AutoState::CancelResponded);
            QVERIFY(!driveBtn->isEnabled());
        }
    }

    // QSettings write/sync failure before 'B' blocks 'B', fails closed, and forbids operator bypass
    void test12_storageAccessErrorBlocksBAndForbidsBypass()
    {
        QTemporaryDir dir;
        const QString blockerFile = dir.filePath(QStringLiteral("not_a_dir"));
        {
            QFile f(blockerFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("lock");
        }
        const QString badPath = blockerFile + QStringLiteral("/auto_state.ini");

        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), badPath);
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QVERIFY(!w.hasStorageError());
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::NotSaved);
        connectFakeRobot(w, *tr);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);

        tr->written.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);

        QCOMPARE(tr->written, QByteArray());
        QVERIFY(w.hasStorageError());
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        {
            QTemporaryDir roDir;
            const QString roPath = roDir.filePath(QStringLiteral("ro_state.ini"));
            {
                QFile f(roPath);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=false\n");
            }
            QVERIFY(QFile::setPermissions(roPath, QFileDevice::ReadOwner | QFileDevice::ReadUser));

            auto* trRo = new FakeRobotTransport();
            RobotControlWindow wRo(false, trRo, fastTimings(), roPath);
            wRo.resize(1000, 680);
            wRo.show();
            QVERIFY(QTest::qWaitForWindowActive(&wRo));
            QVERIFY(!wRo.hasStorageError());
            connectFakeRobot(wRo, *trRo);

            QTest::mouseClick(findVisibleButton(wRo, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(wRo, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
            trRo->written.clear();
            QTest::mouseClick(findVisibleButton(wRo, QStringLiteral("Save Auto Mode")), Qt::LeftButton);

            QCOMPARE(trRo->written, QByteArray());
            QVERIFY(wRo.hasStorageError());
            QCOMPARE(wRo.autoState(), RobotControlWindow::AutoState::Unverified);

            QTest::mouseClick(findVisibleButton(wRo, QStringLiteral("Cancel (X) and Back")), Qt::LeftButton);
            trRo->injectLine("IDLE");
            auto* driveBtn = findVisibleButton(wRo, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());
            QVERIFY(findVisibleButton(wRo, QStringLiteral("Confirm Physical Safety")) == nullptr);

            QFile::setPermissions(roPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
    }

    // Unreadable or invalid settings files fail closed and forbid operator bypass
    void test13_unreadableAndInvalidSettingsFailClosed()
    {
        {
            QTemporaryDir dir;
            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), dir.path());
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));
            QVERIFY(w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
            tr->injectLine("ROBOT_DUAL_V3");
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::Ready);
            tr->injectLine("IDLE");
            auto* driveBtn = findVisibleButton(w, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());
            QVERIFY(findVisibleButton(w, QStringLiteral("Confirm Physical Safety")) == nullptr);
        }

        {
            QTemporaryDir dir;
            const QString badIni = dir.filePath(QStringLiteral("corrupt.ini"));
            {
                QFile f(badIni);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=not_a_boolean\n");
            }
            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), badIni);
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));
            QVERIFY(w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
            tr->injectLine("ROBOT_DUAL_V3");
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::Ready);
            tr->injectLine("IDLE");
            auto* driveBtn = findVisibleButton(w, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());
            QVERIFY(findVisibleButton(w, QStringLiteral("Confirm Physical Safety")) == nullptr);
        }
    }

    // Stale, unsolicited, post-timeout, and duplicate PIN_READY packets never advance the checklist
    void test14_staleAndUnsolicitedPinReadyNeverAdvanceChecklist()
    {
        QTemporaryDir dir;
        const QString stateFile = dir.filePath(QStringLiteral("stale_pin.ini"));
        {
            QFile f(stateFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("auto_unverified=true\n");
        }

        auto* tr = new FakeRobotTransport();
        RobotControlWindow w(false, tr, fastTimings(), stateFile);
        w.resize(1000, 680);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
        QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
        tr->injectLine("ROBOT_DUAL_V3");
        QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::Ready);
        QVERIFY(tr->written.contains('?'));
        QVERIFY(tr->written.contains('X'));

        QTRY_COMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
        QVERIFY(findVisibleButton(w, QStringLiteral("Save Auto Mode")) != nullptr);

        tr->injectLine("PIN_READY");
        QVERIFY(findVisibleButton(w, QStringLiteral("Save Auto Mode")) != nullptr);
        QVERIFY(findVisibleButton(w, QStringLiteral("Disconnect USB")) == nullptr);
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        tr->written.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        QCOMPARE(tr->written, QByteArray("B"));
        QTRY_COMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
        tr->injectLine("PIN_READY");
        QVERIFY(findVisibleButton(w, QStringLiteral("Save Auto Mode")) != nullptr);
        QVERIFY(findVisibleButton(w, QStringLiteral("Disconnect USB")) == nullptr);
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);

        tr->written.clear();
        QTest::mouseClick(findVisibleButton(w, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
        QCOMPARE(tr->written, QByteArray("B"));
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::SavePending);
        tr->injectLine("PIN_READY");
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Saved);
        QVERIFY(findVisibleButton(w, QStringLiteral("Disconnect USB")) != nullptr);

        tr->injectLine("PIN_READY");
        QVERIFY(findVisibleButton(w, QStringLiteral("Disconnect USB")) != nullptr);
        QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Saved);
    }

    // Legacy QSettings paths preserve unverified warnings and fail closed on conflicts
    void test15_legacyQSettingsCompatibilityPreservesWarnings()
    {
        // Case A: Legacy path holds auto_unverified=true while new path does not exist yet
        {
            QTemporaryDir dir;
            const QString newPath = dir.filePath(QStringLiteral("ObstacleAvoidanceRobotQt/auto_state.ini"));
            const QString legacyPath = dir.filePath(QStringLiteral("RobotTichHopQt/auto_state.ini"));
            QVERIFY(QDir().mkpath(QFileInfo(legacyPath).absolutePath()));
            {
                QFile f(legacyPath);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=true\n");
            }

            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), newPath, QStringList{legacyPath});
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));

            QVERIFY(!w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(w.hasUnverifiedAuto());

            // Verify warning was copied to the new path and the legacy file was preserved
            QVERIFY(QFileInfo::exists(newPath));
            QVERIFY(QFileInfo::exists(legacyPath));
            QSettings migrated(newPath, QSettings::IniFormat);
            QCOMPARE(migrated.value(QStringLiteral("auto_unverified")).toBool(), true);

            // Reconnect sends recovery 'X' and keeps Manual locked until operator safety confirmation
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
            tr->written.clear();
            tr->injectLine("ROBOT_DUAL_V3");
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::Ready);
            QCOMPARE(tr->written, QByteArray("X"));
            tr->injectLine("IDLE");
            auto* driveBtn = findVisibleButton(w, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());
        }

        // Case B: Corrupt legacy file fails closed even when new path does not exist
        {
            QTemporaryDir dir;
            const QString newPath = dir.filePath(QStringLiteral("ObstacleAvoidanceRobotQt/auto_state.ini"));
            const QString legacyPath = dir.filePath(QStringLiteral("RobotTichHopQt/auto_state.ini"));
            QVERIFY(QDir().mkpath(QFileInfo(legacyPath).absolutePath()));
            {
                QFile f(legacyPath);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=corrupt_value\n");
            }

            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), newPath, QStringList{legacyPath});
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));

            QVERIFY(w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(QFileInfo::exists(legacyPath));
        }

        // Case C: Clean legacy file (auto_unverified=false) keeps normal initial state
        {
            QTemporaryDir dir;
            const QString newPath = dir.filePath(QStringLiteral("ObstacleAvoidanceRobotQt/auto_state.ini"));
            const QString legacyPath = dir.filePath(QStringLiteral("RobotTichHopQt/auto_state.ini"));
            QVERIFY(QDir().mkpath(QFileInfo(legacyPath).absolutePath()));
            {
                QFile f(legacyPath);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=false\n");
            }

            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), newPath, QStringList{legacyPath});
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));

            QVERIFY(!w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::NotSaved);
        }

        // Case D: Valid clean primary + unverified legacy conservatively preserves warning
        // without causing a permanent storage-error lockout or deleting legacy files
        {
            QTemporaryDir dir;
            const QString newPath = dir.filePath(QStringLiteral("Roaming/ObstacleAvoidanceRobotQt/auto_state.ini"));
            const QString legacyRoaming = dir.filePath(QStringLiteral("Roaming/RobotTichHopQt/auto_state.ini"));
            const QString legacyLocal = dir.filePath(QStringLiteral("Local/RobotTichHopQt/auto_state.ini"));
            QVERIFY(QDir().mkpath(QFileInfo(newPath).absolutePath()));
            QVERIFY(QDir().mkpath(QFileInfo(legacyRoaming).absolutePath()));
            QVERIFY(QDir().mkpath(QFileInfo(legacyLocal).absolutePath()));
            {
                QFile f(newPath);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=false\n");
            }
            {
                QFile f(legacyRoaming);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=true\n");
            }

            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), newPath, QStringList{legacyRoaming, legacyLocal});
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));

            QVERIFY(!w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(w.hasUnverifiedAuto());
            QVERIFY(QFileInfo::exists(newPath));
            QVERIFY(QFileInfo::exists(legacyRoaming));
            QSettings updatedPrimary(newPath, QSettings::IniFormat);
            QCOMPARE(updatedPrimary.value(QStringLiteral("auto_unverified")).toBool(), true);

            // Reconnect sends 'X' and keeps Manual locked until explicit operator safety confirmation
            QTest::mouseClick(findVisibleButton(w, QStringLiteral("Connect Robot")), Qt::LeftButton);
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::HandshakeWait);
            tr->written.clear();
            tr->injectLine("ROBOT_DUAL_V3");
            QTRY_COMPARE(w.linkState(), RobotControlWindow::LinkState::Ready);
            QCOMPARE(tr->written, QByteArray("X"));
            tr->injectLine("IDLE");
            auto* driveBtn = findVisibleButton(w, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());
            auto* confirmBtn = findVisibleButton(w, QStringLiteral("Confirm Physical Safety"));
            QVERIFY(confirmBtn != nullptr);
            QTest::mouseClick(confirmBtn, Qt::LeftButton);
            QVERIFY(w.operatorSafetyConfirmed());
            QVERIFY(driveBtn->isEnabled());
        }

        // Case E: Internally conflicting keys inside a single state file remain fail closed
        {
            QTemporaryDir dir;
            const QString stateFile = dir.filePath(QStringLiteral("conflict_single.ini"));
            {
                QFile f(stateFile);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=false\nauto_state=5\n");
            }

            auto* tr = new FakeRobotTransport();
            RobotControlWindow w(false, tr, fastTimings(), stateFile);
            w.resize(1000, 680);
            w.show();
            QVERIFY(QTest::qWaitForWindowActive(&w));

            QVERIFY(w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
        }
    }

    // Actual default QStandardPaths resolver covers Roaming AppDataLocation and intermediate Local path
    void test16_defaultPathResolverAndIsolatedDefaultConstructor()
    {
        const QString savedAppName = QCoreApplication::applicationName();
        const bool savedTestMode = QStandardPaths::isTestModeEnabled();
        struct RestoreGuard {
            QString appName;
            bool testMode;
            QStringList filesToClean;
            ~RestoreGuard() {
                for (const QString& f : filesToClean) QFile::remove(f);
                QStandardPaths::setTestModeEnabled(testMode);
                QCoreApplication::setApplicationName(appName);
            }
        } guard{savedAppName, savedTestMode, {}};

        // Part A: Verify actual non-test-mode path resolution (read-only, no writes to real user data)
        QStandardPaths::setTestModeEnabled(false);
        QCoreApplication::setApplicationName(QStringLiteral("RobotTichHopQt"));
        const QString expectedOriginalRoaming = QDir::cleanPath(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/auto_state.ini"));
        const QString expectedIntermediateLocal = QDir::cleanPath(
            QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/RobotTichHopQt/auto_state.ini"));

        QCoreApplication::setApplicationName(QStringLiteral("ObstacleAvoidanceRobotQt"));
        const QString expectedCurrentPrimary = QDir::cleanPath(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/auto_state.ini"));

        QCOMPARE(RobotControlWindow::defaultStateFilePath(true), QString());
        QVERIFY(RobotControlWindow::defaultLegacyStateFilePaths(true).isEmpty());
        QCOMPARE(RobotControlWindow::defaultStateFilePath(false), expectedCurrentPrimary);

        const QStringList resolvedLegacy = RobotControlWindow::defaultLegacyStateFilePaths(false);
        QVERIFY2(resolvedLegacy.contains(expectedOriginalRoaming),
                 qPrintable(QStringLiteral("Missing original AppDataLocation path: ") + expectedOriginalRoaming));
        QVERIFY2(resolvedLegacy.contains(expectedIntermediateLocal),
                 qPrintable(QStringLiteral("Missing intermediate GenericDataLocation path: ") + expectedIntermediateLocal));
#ifdef Q_OS_WIN
        QVERIFY(expectedCurrentPrimary.contains(QStringLiteral("/AppData/Roaming/ObstacleAvoidanceRobotQt/auto_state.ini"),
                                                Qt::CaseInsensitive));
        QVERIFY(expectedOriginalRoaming.contains(QStringLiteral("/AppData/Roaming/RobotTichHopQt/auto_state.ini"),
                                                 Qt::CaseInsensitive));
        QVERIFY(expectedIntermediateLocal.contains(QStringLiteral("/AppData/Local/RobotTichHopQt/auto_state.ini"),
                                                   Qt::CaseInsensitive));
#endif

        // Part B: Verify actual 1-argument RobotControlWindow(false) using isolated QStandardPaths test mode
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("RobotTichHopQt"));
        const QString testOriginalLegacy = QDir::cleanPath(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/auto_state.ini"));
        const QString testIntermediateLegacy = QDir::cleanPath(
            QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/RobotTichHopQt/auto_state.ini"));

        QCoreApplication::setApplicationName(QStringLiteral("ObstacleAvoidanceRobotQt"));
        const QString testPrimary = RobotControlWindow::defaultStateFilePath(false);
        const QStringList testLegacyList = RobotControlWindow::defaultLegacyStateFilePaths(false);
        QVERIFY(testLegacyList.contains(testOriginalLegacy));
        QVERIFY(testLegacyList.contains(testIntermediateLegacy));
        guard.filesToClean = QStringList{testPrimary, testOriginalLegacy, testIntermediateLegacy};

        auto cleanTestFiles = [&]() {
            QFile::remove(testPrimary);
            QFile::remove(testOriginalLegacy);
            QFile::remove(testIntermediateLegacy);
        };

        // Subcase B1: Original AppDataLocation (Roaming) warning detected by default constructor
        cleanTestFiles();
        QVERIFY(QDir().mkpath(QFileInfo(testOriginalLegacy).absolutePath()));
        {
            QFile f(testOriginalLegacy);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("auto_unverified=true\n");
        }
        {
            RobotControlWindow w(false);
            QVERIFY(!w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(w.hasUnverifiedAuto());
            QVERIFY(QFileInfo::exists(testPrimary));
            QVERIFY(QFileInfo::exists(testOriginalLegacy));
        }

        // Subcase B2: Intermediate GenericDataLocation (Local) warning detected by default constructor
        if (testIntermediateLegacy != testOriginalLegacy) {
            cleanTestFiles();
            QVERIFY(QDir().mkpath(QFileInfo(testIntermediateLegacy).absolutePath()));
            {
                QFile f(testIntermediateLegacy);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("auto_unverified=true\n");
            }
            {
                RobotControlWindow w(false);
                QVERIFY(!w.hasStorageError());
                QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
                QVERIFY(w.hasUnverifiedAuto());
                QVERIFY(QFileInfo::exists(testPrimary));
                QVERIFY(QFileInfo::exists(testIntermediateLegacy));
            }
        }

        // Subcase B3: Valid clean primary (false) + unverified original legacy (true)
        // conservatively preserves warning without triggering a storage error
        cleanTestFiles();
        QVERIFY(QDir().mkpath(QFileInfo(testPrimary).absolutePath()));
        QVERIFY(QDir().mkpath(QFileInfo(testOriginalLegacy).absolutePath()));
        {
            QFile f(testPrimary);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("auto_unverified=false\n");
        }
        {
            QFile f(testOriginalLegacy);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("auto_unverified=true\n");
        }
        {
            RobotControlWindow w(false);
            QVERIFY(!w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(w.hasUnverifiedAuto());
            QVERIFY(QFileInfo::exists(testPrimary));
            QVERIFY(QFileInfo::exists(testOriginalLegacy));
            QSettings migrated(testPrimary, QSettings::IniFormat);
            QCOMPARE(migrated.value(QStringLiteral("auto_unverified")).toBool(), true);
        }

        // Subcase B4: Internally inconsistent original legacy file fails closed via default constructor
        cleanTestFiles();
        QVERIFY(QDir().mkpath(QFileInfo(testOriginalLegacy).absolutePath()));
        {
            QFile f(testOriginalLegacy);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("auto_unverified=false\nauto_state=5\n");
        }
        {
            RobotControlWindow w(false);
            QVERIFY(w.hasStorageError());
            QCOMPARE(w.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(QFileInfo::exists(testOriginalLegacy));
        }
    }

    // Lifecycle: clean legacy file -> save Auto -> restart preserves warning with usable safety recovery
    void test17_cleanLegacyThenSaveAutoRestartPreservesRecoverableWarning()
    {
        QTemporaryDir dir;
        const QString primaryPath = dir.filePath(QStringLiteral("Roaming/ObstacleAvoidanceRobotQt/auto_state.ini"));
        const QString legacyPath = dir.filePath(QStringLiteral("Roaming/RobotTichHopQt/auto_state.ini"));
        QVERIFY(QDir().mkpath(QFileInfo(legacyPath).absolutePath()));
        {
            QFile f(legacyPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("auto_unverified=false\n");
        }

        // Session 1: starts cleanly with valid clean legacy file, saves Auto ('B' + PIN_READY), closes
        {
            auto* tr1 = new FakeRobotTransport();
            RobotControlWindow w1(false, tr1, fastTimings(), primaryPath, QStringList{legacyPath});
            w1.resize(1000, 680);
            w1.show();
            QVERIFY(QTest::qWaitForWindowActive(&w1));
            QVERIFY(!w1.hasStorageError());
            QCOMPARE(w1.autoState(), RobotControlWindow::AutoState::NotSaved);
            connectFakeRobot(w1, *tr1);

            QTest::mouseClick(findVisibleButton(w1, QStringLiteral("Setup Autonomous")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w1, QStringLiteral("Confirmed OFF")), Qt::LeftButton);
            QTest::mouseClick(findVisibleButton(w1, QStringLiteral("Save Auto Mode")), Qt::LeftButton);
            tr1->injectLine("PIN_READY");
            QCOMPARE(w1.autoState(), RobotControlWindow::AutoState::Saved);
            QVERIFY(QFileInfo::exists(primaryPath));
            QVERIFY(QFileInfo::exists(legacyPath));
        }

        // Session 2: restart with primary=true and preserved legacy=false -> NO storage-error lockout,
        // warning preserved, Manual stays locked until recovery 'X', IDLE, and explicit operator safety confirmation
        {
            auto* tr2 = new FakeRobotTransport();
            RobotControlWindow w2(false, tr2, fastTimings(), primaryPath, QStringList{legacyPath});
            w2.resize(1000, 680);
            w2.show();
            QVERIFY(QTest::qWaitForWindowActive(&w2));

            QVERIFY(!w2.hasStorageError());
            QCOMPARE(w2.autoState(), RobotControlWindow::AutoState::Unverified);
            QVERIFY(w2.hasUnverifiedAuto());
            QVERIFY(QFileInfo::exists(legacyPath));

            auto* stack = w2.findChild<QStackedWidget*>();
            QTest::mouseClick(findVisibleButton(w2, QStringLiteral("Connect Robot")), Qt::LeftButton);
            QTRY_COMPARE(w2.linkState(), RobotControlWindow::LinkState::HandshakeWait);
            tr2->written.clear();
            tr2->injectLine("ROBOT_DUAL_V3");
            QTRY_COMPARE(stack->currentIndex(), 1);
            QCOMPARE(tr2->written, QByteArray("X"));
            QCOMPARE(w2.autoState(), RobotControlWindow::AutoState::CancelRequested);

            auto* driveBtn = findVisibleButton(w2, QStringLiteral("Start Driving"));
            QVERIFY(driveBtn != nullptr && !driveBtn->isEnabled());

            tr2->injectLine("IDLE");
            QCOMPARE(w2.autoState(), RobotControlWindow::AutoState::CancelResponded);
            QVERIFY(!driveBtn->isEnabled());

            auto* confirmBtn = findVisibleButton(w2, QStringLiteral("Confirm Physical Safety"));
            QVERIFY(confirmBtn != nullptr);
            QTest::mouseClick(confirmBtn, Qt::LeftButton);
            QVERIFY(w2.operatorSafetyConfirmed());
            QVERIFY(driveBtn->isEnabled());
            QVERIFY(w2.hasUnverifiedAuto());
        }
    }
};

QTEST_MAIN(RegressionSuite)
#include "test_regression.moc"
