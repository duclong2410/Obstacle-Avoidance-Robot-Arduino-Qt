#pragma once

#include <QSerialPort>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QStackedWidget;

struct SerialPortEntry {
    QString portName;
    QString description;
};

class RobotTransport : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~RobotTransport() override = default;

    virtual QVector<SerialPortEntry> availablePorts() const = 0;
    virtual bool open(const QString& portName, qint32 baudRate) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual QString portName() const = 0;
    virtual qint64 bytesToWrite() const = 0;
    virtual qint64 write(const char* data, qint64 len) = 0;
    virtual bool flush() = 0;
    virtual bool canReadLine() const = 0;
    virtual QByteArray readLine() = 0;
    virtual QString errorString() const = 0;

signals:
    void readyRead();
    void errorOccurred(QSerialPort::SerialPortError error);
};

// Guided 4-screen desktop controller:
// 0 Connect -> 1 Select Mode -> 2 Keyboard Control / 3 Autonomous Setup
class RobotControlWindow : public QWidget
{
    Q_OBJECT

public:
    struct Timings {
        int bootWaitMs = 2000;
        int handshakeTimeoutMs = 1500;
        int saveTimeoutMs = 1500;
        int cancelTimeoutMs = 1500;
        int repeatIntervalMs = 65;
    };

    explicit RobotControlWindow(bool offline = false);
    RobotControlWindow(bool offline, RobotTransport* transport, const Timings& timings,
                       const QString& stateFilePath = QString(),
                       const QStringList& legacyStateFilePaths = QStringList());
    ~RobotControlWindow() override;

    static QString defaultStateFilePath(bool offline);
    static QStringList defaultLegacyStateFilePaths(bool offline);

    enum class LinkState { Disconnected, BootWait, HandshakeWait, Ready };
    enum class AutoState {
        NotSaved,
        SavePending,
        Saved,
        CancelRequested,
        CancelResponded,
        Unverified
    };

    LinkState linkState() const { return linkState_; }
    AutoState autoState() const { return autoState_; }
    bool hasUnverifiedAuto() const { return autoState_ != AutoState::NotSaved || storageError_; }
    bool hasStorageError() const { return storageError_; }
    bool operatorSafetyConfirmed() const { return operatorSafetyConfirmed_; }

signals:
    void commandSent(const QByteArray& command);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum Page { ConnectPage = 0, ModePage = 1, DrivePage = 2, AutoPage = 3 };

    // UI construction and presentation updates
    QWidget* buildHeader();
    QWidget* buildConnectPage();
    QWidget* buildModePage();
    QWidget* buildDrivePage();
    QWidget* buildAutoPage();
    QPushButton* addDirection(const QString& label, const char* name, char direction);
    void showPage(Page page);
    void updateStepper(int active);
    void updatePill();
    void updateFoundCard();
    void updateWarnings();
    void updateDriveStatus();
    void updateAutoSteps();
    void startDriving();
    void openAuto();
    void autoNext();
    void backToMode();
    void confirmOperatorSafety();

    // Persistent EEPROM safety state across application restarts
    void loadPersistedAutoState();
    bool persistAutoState(bool unverifiedFlag, AutoState stateValue);
    bool setAutoState(AutoState next);

    // Serial protocol and motion control logic
    void changeMode();
    void changePermission(bool enabled);
    void repeatDirection();
    void waitFinished();
    void autoTimeout();
    void readSerial();
    void serialError(QSerialPort::SerialPortError error);
    void refreshPorts();
    void toggleConnection();
    void closeLink(const QString& message, bool sendStop = true);
    void lockManual(const QString& statusMessage, bool sendStopX);
    void move(char direction);
    void release();
    void stop();
    void ready();
    void firmwareReply(const QByteArray& reply);
    void updateControls();
    bool batteryMode() const;
    bool send(char direction);

    Timings timings_;
    QString stateFilePath_;
    QStringList legacyStateFilePaths_;
    RobotTransport* transport_;
    QTimer repeat_, settle_, autoTimer_;

    // Internal control state widgets (hidden from view)
    QComboBox* mode_;
    QCheckBox* enable_;

    // Shared layout chrome
    QStackedWidget* pages_;
    QLabel* pill_;
    QLabel* stepDot_[3];
    QLabel* stepText_[3];
    QLabel* status_;

    // Screen 1: Connect Robot
    QComboBox* ports_;
    QPushButton* connect_;
    QPushButton* refresh_;
    QPushButton* otherPort_;
    QLabel* foundIcon_;
    QLabel* foundTitle_;
    QLabel* foundSub_;
    QFrame* connectWarnCard_;
    QLabel* connectWarnBody_;

    // Screen 2: Select Mode
    QFrame* modeWarnCard_;
    QLabel* modeWarnBody_;
    QPushButton* modeConfirmSafety_;
    QPushButton* startDriveBtn_;

    // Screen 3: Keyboard Control
    QLabel* driveStatus_;
    QLabel* lastCmd_;
    QPushButton* resume_;

    // Screen 4: Autonomous Mode Setup
    struct AutoStep { QFrame* row; QLabel* dot; QPushButton* button; QString action; };
    QVector<AutoStep> autoSteps_;
    QLabel* autoProgress_;
    QFrame* autoBar_;
    QPushButton* autoDone_;
    QPushButton* autoBack_;
    int autoStep_ = 0;

    bool offline_;
    LinkState linkState_ = LinkState::Disconnected;
    AutoState autoState_ = AutoState::NotSaved;
    bool connected_ = false;
    bool verified_ = false;
    bool handshakeProbeSent_ = false;
    bool saveCommandSent_ = false;
    bool storageError_ = false;
    bool operatorSafetyConfirmed_ = false;
    int heldKey_ = 0;
    char direction_ = 'X';
    QSet<int> pressedKeys_;
    QSet<int> blockedKeys_;
};
