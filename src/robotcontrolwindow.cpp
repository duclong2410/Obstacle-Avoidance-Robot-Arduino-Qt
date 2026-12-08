#include "robotcontrolwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPair>
#include <QPushButton>
#include <QSerialPortInfo>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTime>
#include <QVBoxLayout>

namespace {

class QtSerialTransport final : public RobotTransport
{
public:
    explicit QtSerialTransport(QObject* parent = nullptr) : RobotTransport(parent)
    {
        connect(&serial_, &QSerialPort::readyRead, this, &RobotTransport::readyRead);
        connect(&serial_, &QSerialPort::errorOccurred,
                this, &RobotTransport::errorOccurred, Qt::QueuedConnection);
    }

    QVector<SerialPortEntry> availablePorts() const override
    {
        QVector<SerialPortEntry> entries;
        for (const auto& port : QSerialPortInfo::availablePorts())
            entries.append({ port.portName(), port.description() });
        return entries;
    }

    bool open(const QString& portName, qint32 baudRate) override
    {
        serial_.setPortName(portName);
        serial_.setBaudRate(baudRate);
        return serial_.open(QIODevice::ReadWrite);
    }

    void close() override { serial_.close(); }
    bool isOpen() const override { return serial_.isOpen(); }
    QString portName() const override { return serial_.portName(); }
    qint64 bytesToWrite() const override { return serial_.bytesToWrite(); }
    qint64 write(const char* data, qint64 len) override { return serial_.write(data, len); }
    bool flush() override { return serial_.flush(); }
    bool canReadLine() const override { return serial_.canReadLine(); }
    QByteArray readLine() override { return serial_.readLine(); }
    QString errorString() const override { return serial_.errorString(); }

private:
    QSerialPort serial_;
};

enum class PersistedFileState { Missing, Clean, Unverified, Error };

PersistedFileState readPersistedStateFile(const QString& path)
{
    const QFileInfo fi(path);
    if (!fi.exists()) return PersistedFileState::Missing;
    if (fi.isDir()) return PersistedFileState::Error;

    QFile probe(path);
    if (!probe.open(QIODevice::ReadOnly)) return PersistedFileState::Error;
    const QByteArray raw = probe.readAll();
    probe.close();

    QSettings settings(path, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) return PersistedFileState::Error;

    if (!settings.contains(QStringLiteral("auto_unverified"))) {
        return raw.trimmed().isEmpty() ? PersistedFileState::Clean : PersistedFileState::Error;
    }

    const QVariant value = settings.value(QStringLiteral("auto_unverified"));
    const QString text = value.toString().trimmed().toLower();
    bool unverified = false;
    if (value.metaType().id() == QMetaType::Bool) {
        unverified = value.toBool();
    } else if (text == QLatin1String("true") || text == QLatin1String("1")) {
        unverified = true;
    } else if (text == QLatin1String("false") || text == QLatin1String("0")) {
        unverified = false;
    } else {
        return PersistedFileState::Error;
    }

    // Cross-check optional auto_state field for internal consistency.
    if (settings.contains(QStringLiteral("auto_state"))) {
        bool ok = false;
        const int stateInt = settings.value(QStringLiteral("auto_state")).toInt(&ok);
        constexpr int kNotSaved = static_cast<int>(RobotControlWindow::AutoState::NotSaved);
        constexpr int kUnverified = static_cast<int>(RobotControlWindow::AutoState::Unverified);
        if (!ok || stateInt < kNotSaved || stateInt > kUnverified) {
            return PersistedFileState::Error;
        }
        if ((stateInt != kNotSaved) != unverified) {
            return PersistedFileState::Error;
        }
    }

    return unverified ? PersistedFileState::Unverified : PersistedFileState::Clean;
}

} // namespace

// ---------------------------------------------------------------------------
// Visual theme and typography tokens
// Primary #1D4ED8 · Success #16A34A · Danger #DC2626
// Text #111827 · Muted #4B5563 / #6B7280 · Surface #F5F6F8
// ---------------------------------------------------------------------------
static const char* kStyle = R"(
QWidget { font-family: 'Be Vietnam Pro', 'Segoe UI'; font-size: 14px; color: #111827; }
RobotControlWindow, QStackedWidget, QWidget#page { background: #F5F6F8; }
QFrame#topbar { background: white; border-bottom: 1px solid #E5E7EB; }
QFrame[card="true"] { background: white; border: 1px solid #E5E7EB; border-radius: 20px; }
QFrame[card="warn"] { background: #FFFBEB; border: 1px solid #FDE68A; border-radius: 20px; }
QFrame[card="mode"] { background: white; border: 2px solid #E5E7EB; border-radius: 20px; }
QFrame[card="mode"]:hover { border-color: #1D4ED8; }
QLabel { background: transparent; border: none; }
QLabel[role="brand"] { font-size: 16px; font-weight: 700; }
QLabel[role="logo"] { background: #1D4ED8; color: white; border-radius: 8px; font-weight: 700; }
QLabel[role="h1"] { font-size: 30px; font-weight: 700; }
QLabel[role="h2"] { font-size: 20px; font-weight: 700; }
QLabel[role="lead"] { font-size: 16px; color: #4B5563; }
QLabel[role="title"] { font-size: 16px; font-weight: 600; }
QLabel[role="body"] { font-size: 15px; color: #4B5563; }
QLabel[role="muted"] { font-size: 13px; color: #6B7280; }
QLabel[role="big"] { font-size: 30px; font-weight: 700; color: #1D4ED8; }
QLabel[role="big"][idle="true"] { color: #6B7280; }
QLabel[role="num"] { background: #DBEAFE; color: #1D4ED8; border-radius: 18px; font-weight: 700; font-size: 15px; }
QLabel[role="icon"] { border-radius: 14px; font-size: 22px; font-weight: 700; }
QLabel[role="icon"][tone="blue"] { background: #DBEAFE; color: #1D4ED8; }
QLabel[role="icon"][tone="amber"] { background: #FEF3C7; color: #B45309; }
QLabel[role="icon"][tone="green"] { background: #DCFCE7; color: #15803D; }
QLabel[role="icon"][tone="gray"] { background: #F3F4F6; color: #6B7280; }
QLabel[role="warnTitle"] { font-size: 15px; font-weight: 700; color: #92400E; }
QLabel[role="warnBody"] { font-size: 14px; color: #78350F; }
QLabel#pill { border-radius: 14px; padding: 4px 14px; font-size: 13px; font-weight: 600; }
QLabel#pill[state="off"] { background: #F3F4F6; color: #4B5563; }
QLabel#pill[state="wait"] { background: #FEF3C7; color: #92400E; }
QLabel#pill[state="on"] { background: #DCFCE7; color: #166534; }
QLabel[role="dot"] { border-radius: 11px; font-size: 12px; font-weight: 700; }
QLabel[role="dot"][state="todo"] { border: 2px solid #D1D5DB; color: #6B7280; }
QLabel[role="dot"][state="active"] { background: #1D4ED8; color: white; }
QLabel[role="dot"][state="done"] { background: #16A34A; color: white; }
QLabel[role="step"] { font-size: 13px; font-weight: 500; color: #6B7280; }
QLabel[role="step"][state="active"] { color: #1D4ED8; }
QLabel[role="step"][state="done"] { color: #15803D; }
QLabel[role="sdot"] { border-radius: 15px; font-size: 13px; font-weight: 700; }
QLabel[role="sdot"][state="todo"] { border: 2px solid #D1D5DB; color: #6B7280; }
QLabel[role="sdot"][state="active"] { background: #1D4ED8; color: white; }
QLabel[role="sdot"][state="done"] { background: #16A34A; color: white; }
QFrame[srow="todo"] { border: 1.5px solid transparent; border-radius: 14px; }
QFrame[srow="active"] { background: #EFF6FF; border: 1.5px solid #BFDBFE; border-radius: 14px; }
QFrame[srow="done"] { border: 1.5px solid transparent; border-radius: 14px; }
QLabel#status { background: white; border-top: 1px solid #E5E7EB; color: #4B5563; font-size: 13px; padding: 8px 32px; }
QPushButton { border-radius: 12px; font-size: 15px; font-weight: 600; padding: 0 18px; min-height: 44px; }
QPushButton[kind="primary"] { background: #1D4ED8; color: white; border: none; min-height: 52px; font-size: 16px; }
QPushButton[kind="primary"]:hover { background: #1E40AF; }
QPushButton[kind="primary"]:disabled { background: #93A8E8; }
QPushButton[kind="small"] { background: #1D4ED8; color: white; border: none; min-height: 40px; font-size: 14px; border-radius: 10px; }
QPushButton[kind="small"]:hover { background: #1E40AF; }
QPushButton[kind="small"]:disabled { background: #93A8E8; }
QPushButton[kind="secondary"] { background: white; color: #111827; border: 1.5px solid #D1D5DB; }
QPushButton[kind="secondary"]:hover { background: #F9FAFB; border-color: #9CA3AF; }
QPushButton[kind="link"] { background: transparent; color: #1D4ED8; border: none; font-weight: 500; min-height: 30px; }
QPushButton[kind="link"]:hover { color: #1E3A8A; text-decoration: underline; }
QPushButton[kind="danger"] { background: #DC2626; color: white; border: none; border-radius: 20px; font-size: 22px; font-weight: 700; min-height: 104px; }
QPushButton[kind="danger"]:hover { background: #B91C1C; }
QPushButton[kind="key"] { background: white; color: #374151; border: 1.5px solid #D1D5DB; border-bottom: 4px solid #D1D5DB; border-radius: 16px; font-size: 17px; min-width: 112px; min-height: 100px; }
QPushButton[kind="key"]:disabled { color: #9CA3AF; background: #F9FAFB; }
QPushButton[kind="key"][active="true"] { background: #1D4ED8; color: white; border: 3px solid #BFDBFE; }
QComboBox { background: white; border: 1.5px solid #D1D5DB; border-radius: 10px; padding: 0 12px; min-height: 40px; }
)";

static void setProp(QWidget* w, const char* name, const QVariant& value)
{
    w->setProperty(name, value);
    w->style()->unpolish(w);
    w->style()->polish(w);
}

static QLabel* text(const QString& s, const char* role, bool wrap = false)
{
    auto* l = new QLabel(s);
    l->setProperty("role", role);
    l->setWordWrap(wrap);
    return l;
}

static QPushButton* button(const QString& s, const char* kind)
{
    auto* b = new QPushButton(s);
    b->setProperty("kind", kind);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

static QFrame* card(const char* kind = "true")
{
    auto* f = new QFrame;
    f->setProperty("card", kind);
    if (QByteArray(kind) != "warn") {
        auto* shadow = new QGraphicsDropShadowEffect(f);
        shadow->setBlurRadius(24);
        shadow->setOffset(0, 4);
        shadow->setColor(QColor(17, 24, 39, 18));
        f->setGraphicsEffect(shadow);
    }
    return f;
}

static QLabel* icon(const QString& s, const char* tone, int size)
{
    auto* l = text(s, "icon");
    l->setProperty("tone", tone);
    l->setFixedSize(size, size);
    l->setAlignment(Qt::AlignCenter);
    return l;
}

static QWidget* page()
{
    auto* w = new QWidget;
    w->setObjectName("page");
    w->setAttribute(Qt::WA_StyledBackground);
    return w;
}

// ===========================================================================
// Construction and UI assembly
// ===========================================================================

QString RobotControlWindow::defaultStateFilePath(bool offline)
{
    if (offline) return QString();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) return QString();
    return QDir::cleanPath(dir + QStringLiteral("/auto_state.ini"));
}

QStringList RobotControlWindow::defaultLegacyStateFilePaths(bool offline)
{
    if (offline) return {};

    QStringList paths;
    const QString primary = defaultStateFilePath(false);
    auto appendUnique = [&](const QString& candidate) {
        const QString clean = QDir::cleanPath(candidate);
        if (!clean.isEmpty() && clean != primary && !paths.contains(clean)) {
            paths.append(clean);
        }
    };

    // 1. Original QStandardPaths::AppDataLocation path used by "RobotTichHopQt"
    //    (Windows Roaming AppData, macOS Application Support, Linux ~/.local/share).
    const QString appDataDir = QDir::cleanPath(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    if (!appDataDir.isEmpty()) {
        const QString appDataParent = QFileInfo(appDataDir).path();
        if (!appDataParent.isEmpty() && appDataParent != appDataDir) {
            appendUnique(appDataParent + QStringLiteral("/RobotTichHopQt/auto_state.ini"));
        }
    }

    // 2. Intermediate GenericDataLocation path (Windows Local AppData) from the initial rename.
    const QString genericDataDir = QDir::cleanPath(
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    if (!genericDataDir.isEmpty()) {
        appendUnique(genericDataDir + QStringLiteral("/RobotTichHopQt/auto_state.ini"));
    }

    return paths;
}

RobotControlWindow::RobotControlWindow(bool offline)
    : RobotControlWindow(offline, nullptr, Timings{},
                         defaultStateFilePath(offline),
                         defaultLegacyStateFilePaths(offline))
{
}

RobotControlWindow::RobotControlWindow(bool offline, RobotTransport* transport, const Timings& timings,
                                       const QString& stateFilePath,
                                       const QStringList& legacyStateFilePaths)
    : timings_(timings),
      stateFilePath_(stateFilePath),
      legacyStateFilePaths_(legacyStateFilePaths),
      transport_(transport ? transport : new QtSerialTransport(this)),
      offline_(offline)
{
    if (transport_->parent() == nullptr) transport_->setParent(this);

    setWindowTitle(tr("Obstacle Avoidance Robot · Desktop Control"));
    setMinimumSize(960, 660);
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(kStyle);

    mode_ = new QComboBox(this);
    mode_->addItem(tr("Manual"));
    mode_->addItem(tr("Battery Autonomous"));
    mode_->hide();
    enable_ = new QCheckBox(this);
    enable_->hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(buildHeader());

    pages_ = new QStackedWidget;
    pages_->addWidget(buildConnectPage());
    pages_->addWidget(buildModePage());
    pages_->addWidget(buildDrivePage());
    pages_->addWidget(buildAutoPage());
    root->addWidget(pages_, 1);

    status_ = new QLabel(tr("Not connected"));
    status_->setObjectName("status");
    status_->setWordWrap(true);
    root->addWidget(status_);

    repeat_.setInterval(timings_.repeatIntervalMs);
    settle_.setSingleShot(true);
    autoTimer_.setSingleShot(true);

    connect(&repeat_, &QTimer::timeout, this, &RobotControlWindow::repeatDirection);
    connect(&settle_, &QTimer::timeout, this, &RobotControlWindow::waitFinished);
    connect(&autoTimer_, &QTimer::timeout, this, &RobotControlWindow::autoTimeout);
    connect(transport_, &RobotTransport::readyRead, this, &RobotControlWindow::readSerial);
    connect(transport_, &RobotTransport::errorOccurred, this, &RobotControlWindow::serialError);
    connect(mode_, &QComboBox::currentIndexChanged, this, &RobotControlWindow::changeMode);
    connect(enable_, &QCheckBox::toggled, this, &RobotControlWindow::changePermission);

    loadPersistedAutoState();
    refreshPorts();
    updateWarnings();
    showPage(ConnectPage);
    updatePill();
    if (storageError_) {
        status_->setText(tr("Failed to read safety state file (QSettings) · Manual control locked until resolved"));
    } else if (hasUnverifiedAuto()) {
        status_->setText(tr("Warning: Autonomous mode request (EEPROM) from a previous session has not been verified as cleared"));
    }
    qApp->installEventFilter(this);
}

RobotControlWindow::~RobotControlWindow()
{
    qApp->removeEventFilter(this);
    const bool preserveAutoEeprom = (autoState_ == AutoState::Saved ||
                                     autoState_ == AutoState::SavePending);
    closeLink(QString(), !preserveAutoEeprom);
}

void RobotControlWindow::loadPersistedAutoState()
{
    if (stateFilePath_.isEmpty()) {
        if (!offline_) {
            storageError_ = true;
            autoState_ = AutoState::Unverified;
            operatorSafetyConfirmed_ = false;
        }
        return;
    }

    const PersistedFileState primary = readPersistedStateFile(stateFilePath_);
    bool hasError = (primary == PersistedFileState::Error);
    bool hasUnverified = (primary == PersistedFileState::Unverified);

    QStringList checkedPaths;
    checkedPaths.append(QDir::cleanPath(stateFilePath_));
    for (const QString& legacyPath : legacyStateFilePaths_) {
        const QString clean = QDir::cleanPath(legacyPath);
        if (clean.isEmpty() || checkedPaths.contains(clean)) continue;
        checkedPaths.append(clean);

        const PersistedFileState state = readPersistedStateFile(clean);
        if (state == PersistedFileState::Error) hasError = true;
        else if (state == PersistedFileState::Unverified) hasUnverified = true;
    }

    // Fail closed only on genuine storage errors (unreadable, invalid, or internally contradictory files).
    if (hasError) {
        storageError_ = true;
        autoState_ = AutoState::Unverified;
        operatorSafetyConfirmed_ = false;
        return;
    }

    // Valid historical state differences across locations conservatively preserve any unverified warning
    // without triggering a permanent storage-error lockout or deleting legacy files.
    if (hasUnverified) {
        autoState_ = AutoState::Unverified;
        operatorSafetyConfirmed_ = false;
        if (primary != PersistedFileState::Unverified) {
            // Persist the unverified warning to the current path (fail closed if write fails).
            persistAutoState(true, AutoState::Unverified);
        }
    }
}

bool RobotControlWindow::persistAutoState(bool unverifiedFlag, AutoState stateValue)
{
    if (storageError_) return false;
    if (stateFilePath_.isEmpty()) {
        if (offline_) return true;
        storageError_ = true;
        return false;
    }

    const QFileInfo fi(stateFilePath_);
    if (fi.exists() && fi.isDir()) {
        storageError_ = true;
        return false;
    }
    if (!QDir().mkpath(fi.absolutePath())) {
        storageError_ = true;
        return false;
    }

    QSettings settings(stateFilePath_, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        storageError_ = true;
        return false;
    }
    settings.setValue(QStringLiteral("auto_unverified"), unverifiedFlag);
    settings.setValue(QStringLiteral("auto_state"), static_cast<int>(stateValue));
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        storageError_ = true;
        return false;
    }

    const QFileInfo after(stateFilePath_);
    if (!after.exists() || !after.isFile()) {
        storageError_ = true;
        return false;
    }

    storageError_ = false;
    return true;
}

bool RobotControlWindow::setAutoState(AutoState next)
{
    autoState_ = next;
    if (next == AutoState::SavePending ||
        next == AutoState::Saved ||
        next == AutoState::CancelRequested ||
        next == AutoState::CancelResponded ||
        next == AutoState::Unverified) {
        operatorSafetyConfirmed_ = false;
    }
    const bool ok = persistAutoState(next != AutoState::NotSaved, next);
    if (!ok) {
        operatorSafetyConfirmed_ = false;
    }
    updateWarnings();
    return ok;
}

QWidget* RobotControlWindow::buildHeader()
{
    auto* bar = new QFrame;
    bar->setObjectName("topbar");
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(32, 14, 32, 14);

    auto* logo = text("R", "logo");
    logo->setFixedSize(32, 32);
    logo->setAlignment(Qt::AlignCenter);
    row->addWidget(logo);
    row->addSpacing(8);
    row->addWidget(text(tr("Obstacle Avoidance Robot"), "brand"));
    row->addStretch();

    const QString names[3] = { tr("Connect"), tr("Select Mode"), tr("Control") };
    for (int i = 0; i < 3; ++i) {
        if (i > 0) {
            auto* line = new QFrame;
            line->setFixedSize(28, 2);
            line->setStyleSheet("background: #D1D5DB;");
            row->addSpacing(8);
            row->addWidget(line);
            row->addSpacing(8);
        }
        stepDot_[i] = text(QString::number(i + 1), "dot");
        stepDot_[i]->setFixedSize(22, 22);
        stepDot_[i]->setAlignment(Qt::AlignCenter);
        stepText_[i] = text(names[i], "step");
        row->addWidget(stepDot_[i]);
        row->addSpacing(6);
        row->addWidget(stepText_[i]);
    }
    row->addStretch();

    pill_ = new QLabel;
    pill_->setObjectName("pill");
    row->addWidget(pill_);
    return bar;
}

// --- Screen 1: Connect Robot -------------------------------------------------
QWidget* RobotControlWindow::buildConnectPage()
{
    auto* w = page();
    auto* row = new QHBoxLayout(w);
    row->setContentsMargins(56, 40, 56, 40);
    row->setSpacing(48);

    auto* left = new QVBoxLayout;
    left->setSpacing(24);
    left->addStretch();
    auto* head = new QVBoxLayout;
    head->setSpacing(6);
    head->addWidget(text(tr("Connect to Robot"), "h1"));
    head->addWidget(text(tr("Follow the two steps below. Setup takes only a few seconds."), "lead", true));
    left->addLayout(head);

    const QString titles[2] = {
        tr("Connect the robot to your PC via USB"),
        tr("Click \"Connect Robot\"")
    };
    const QString subs[2] = {
        tr("The power LED on the Arduino board should illuminate."),
        tr("The app prioritizes Arduino/CH340 ports and verifies the firmware handshake.")
    };
    for (int i = 0; i < 2; ++i) {
        auto* item = new QHBoxLayout;
        item->setSpacing(16);
        auto* num = text(QString::number(i + 1), "num");
        num->setFixedSize(36, 36);
        num->setAlignment(Qt::AlignCenter);
        item->addWidget(num, 0, Qt::AlignTop);
        auto* col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(text(titles[i], "title", true));
        col->addWidget(text(subs[i], "muted", true));
        item->addLayout(col, 1);
        left->addLayout(item);
    }

    connectWarnCard_ = card("warn");
    auto* cw = new QVBoxLayout(connectWarnCard_);
    cw->setContentsMargins(18, 14, 18, 14);
    cw->setSpacing(4);
    cw->addWidget(text(tr("Autonomous State Warning (EEPROM)"), "warnTitle"));
    connectWarnBody_ = text(QString(), "warnBody", true);
    cw->addWidget(connectWarnBody_);
    connectWarnCard_->hide();
    left->addWidget(connectWarnCard_);

    left->addStretch();
    row->addLayout(left, 1);

    auto* box = card();
    auto* col = new QVBoxLayout(box);
    col->setContentsMargins(28, 28, 28, 28);
    col->setSpacing(16);

    auto* found = new QHBoxLayout;
    found->setSpacing(14);
    foundIcon_ = icon("✓", "green", 48);
    found->addWidget(foundIcon_);
    auto* foundText = new QVBoxLayout;
    foundText->setSpacing(2);
    foundTitle_ = text(QString(), "title");
    foundSub_ = text(QString(), "muted", true);
    foundText->addWidget(foundTitle_);
    foundText->addWidget(foundSub_);
    found->addLayout(foundText, 1);
    col->addLayout(found);

    ports_ = new QComboBox;
    ports_->hide();
    col->addWidget(ports_);

    connect_ = button(tr("Connect Robot"), "primary");
    col->addWidget(connect_);

    auto* links = new QHBoxLayout;
    otherPort_ = button(tr("Choose another port"), "link");
    refresh_ = button(tr("Refresh"), "link");
    links->addStretch();
    links->addWidget(otherPort_);
    links->addWidget(refresh_);
    links->addStretch();
    col->addLayout(links);

    auto* line = new QFrame;
    line->setFixedHeight(1);
    line->setStyleSheet("background: #E5E7EB; border: none;");
    col->addWidget(line);

    col->addWidget(text(tr("Robot not detected?"), "title"));
    col->addWidget(text(tr("• Unplug and reconnect the USB cable, or try another cable\n"
                           "• Verify ObstacleAvoidanceRobot.ino is uploaded to the Arduino"), "body", true));

    auto* right = new QVBoxLayout;
    right->addStretch();
    right->addWidget(box);
    right->addStretch();
    row->addLayout(right, 1);

    connect(connect_, &QPushButton::clicked, this, &RobotControlWindow::toggleConnection);
    connect(refresh_, &QPushButton::clicked, this, &RobotControlWindow::refreshPorts);
    connect(otherPort_, &QPushButton::clicked, this, [this] { ports_->setVisible(!ports_->isVisible()); });
    connect(ports_, &QComboBox::currentIndexChanged, this, &RobotControlWindow::updateFoundCard);
    return w;
}

// --- Screen 2: Select Mode ---------------------------------------------------
QWidget* RobotControlWindow::buildModePage()
{
    auto* w = page();
    auto* col = new QVBoxLayout(w);
    col->setContentsMargins(56, 26, 56, 24);
    col->setSpacing(16);
    auto* head = new QVBoxLayout;
    head->setSpacing(6);
    head->addWidget(text(tr("Select Operating Mode"), "h1"));
    head->addWidget(text(tr("Choose how you want to operate the robot. You can switch modes at any time."), "lead", true));
    col->addLayout(head);

    modeWarnCard_ = card("warn");
    auto* mw = new QHBoxLayout(modeWarnCard_);
    mw->setContentsMargins(20, 14, 20, 14);
    mw->setSpacing(16);
    auto* mwt = new QVBoxLayout;
    mwt->setSpacing(4);
    mwt->addWidget(text(tr("Unverified Autonomous EEPROM State"), "warnTitle"));
    modeWarnBody_ = text(QString(), "warnBody", true);
    mwt->addWidget(modeWarnBody_);
    mw->addLayout(mwt, 1);
    modeConfirmSafety_ = button(tr("Confirm Physical Safety"), "secondary");
    connect(modeConfirmSafety_, &QPushButton::clicked, this, &RobotControlWindow::confirmOperatorSafety);
    mw->addWidget(modeConfirmSafety_, 0, Qt::AlignVCenter);
    modeWarnCard_->hide();
    col->addWidget(modeWarnCard_);

    auto* row = new QHBoxLayout;
    row->setSpacing(24);
    struct Option { QString icon, tone, title, body, note, action; const char* kind; };
    const Option options[2] = {
        { "↑↓", "blue", tr("Keyboard Control"),
          tr("Hold an arrow key to send drive commands. Release the key to send STOP."),
          tr("Requires USB connection while driving"), tr("Start Driving"), "primary" },
        { "◎", "amber", tr("Autonomous Obstacle Avoidance"),
          tr("Save autonomous mode to EEPROM, unplug USB, and power Arduino and motors by battery."),
          tr("Guided 5-step checklist"), tr("Setup Autonomous"), "secondary" },
    };
    for (int i = 0; i < 2; ++i) {
        auto* box = card("mode");
        auto* c = new QVBoxLayout(box);
        c->setContentsMargins(28, 22, 28, 22);
        c->setSpacing(12);
        c->addWidget(icon(options[i].icon, options[i].tone.toLatin1().constData(), 56));
        c->addWidget(text(options[i].title, "h2"));
        c->addWidget(text(options[i].body, "body", true));
        c->addWidget(text(options[i].note, "muted"));
        c->addStretch();
        auto* go = button(options[i].action, options[i].kind);
        go->setFixedHeight(52);
        c->addWidget(go);
        row->addWidget(box, 1);
        if (i == 0) {
            startDriveBtn_ = go;
            connect(go, &QPushButton::clicked, this, &RobotControlWindow::startDriving);
        } else {
            connect(go, &QPushButton::clicked, this, &RobotControlWindow::openAuto);
        }
    }
    col->addLayout(row);

    auto* bottom = new QHBoxLayout;
    auto* disconnect = button(tr("Disconnect"), "link");
    connect(disconnect, &QPushButton::clicked, this, &RobotControlWindow::toggleConnection);
    bottom->addStretch();
    bottom->addWidget(disconnect);
    col->addLayout(bottom);
    col->addStretch();
    return w;
}

// --- Screen 3: Keyboard Control ----------------------------------------------
QWidget* RobotControlWindow::buildDrivePage()
{
    auto* w = page();
    auto* row = new QHBoxLayout(w);
    row->setContentsMargins(40, 32, 40, 32);
    row->setSpacing(24);

    auto* main = card();
    auto* m = new QVBoxLayout(main);
    m->setContentsMargins(32, 28, 32, 24);
    m->setSpacing(6);
    m->addWidget(text(tr("Keyboard Control"), "h1"));
    m->addWidget(text(tr("Hold an arrow key on your keyboard or press a direction button below. Releasing sends a stop command."), "body", true));
    m->addStretch();

    auto* keys = new QGridLayout;
    keys->setSpacing(10);
    keys->addWidget(addDirection(tr("↑\nForward"), "up", 'U'), 0, 1);
    keys->addWidget(addDirection(tr("←\nLeft"), "left", 'L'), 1, 0);
    keys->addWidget(addDirection(tr("↓\nReverse"), "down", 'D'), 1, 1);
    keys->addWidget(addDirection(tr("→\nRight"), "right", 'R'), 1, 2);
    auto* keysRow = new QHBoxLayout;
    keysRow->addStretch();
    keysRow->addLayout(keys);
    keysRow->addStretch();
    m->addLayout(keysRow);
    m->addStretch();
    m->addWidget(text(tr("Note: control commands are only sent while this window is active."), "muted", true));
    row->addWidget(main, 1);

    auto* side = new QVBoxLayout;
    side->setSpacing(16);
    auto* state = card();
    state->setFixedWidth(300);
    auto* s = new QVBoxLayout(state);
    s->setContentsMargins(24, 22, 24, 22);
    s->setSpacing(4);
    s->addWidget(text(tr("Active Command"), "muted"));
    driveStatus_ = text(QString(), "big");
    s->addWidget(driveStatus_);
    lastCmd_ = text(tr("No commands sent yet"), "muted");
    s->addWidget(lastCmd_);
    resume_ = button(tr("Resume Driving"), "small");
    s->addSpacing(6);
    s->addWidget(resume_);
    side->addWidget(state);

    auto* halt = button(tr("Emergency Stop\n(Spacebar)"), "danger");
    halt->setFixedWidth(300);
    side->addWidget(halt);
    side->addStretch();

    auto* change = button(tr("Switch Mode"), "secondary");
    change->setFixedWidth(300);
    side->addWidget(change);
    auto* disconnect = button(tr("Disconnect"), "link");
    side->addWidget(disconnect, 0, Qt::AlignHCenter);
    row->addLayout(side);

    connect(halt, &QPushButton::clicked, this, &RobotControlWindow::stop);
    connect(resume_, &QPushButton::clicked, this, &RobotControlWindow::startDriving);
    connect(change, &QPushButton::clicked, this, &RobotControlWindow::backToMode);
    connect(disconnect, &QPushButton::clicked, this, &RobotControlWindow::toggleConnection);
    return w;
}

// --- Screen 4: Autonomous Mode Setup -----------------------------------------
QWidget* RobotControlWindow::buildAutoPage()
{
    auto* w = page();
    auto* row = new QHBoxLayout(w);
    row->setContentsMargins(40, 28, 40, 28);
    row->setSpacing(24);

    auto* main = card();
    auto* m = new QVBoxLayout(main);
    m->setContentsMargins(28, 24, 28, 24);
    m->setSpacing(6);
    m->addWidget(text(tr("Autonomous Mode Setup"), "h1"));
    m->addWidget(text(tr("Complete the 5 steps in order. Each completed step turns green."), "body", true));
    m->addSpacing(6);

    const QString steps[5][3] = {
        { tr("Turn OFF the battery power switch"),
          tr("Ensure battery power is OFF while preparing the robot over USB."),
          tr("Confirmed OFF") },
        { tr("Click \"Save Auto Mode\""),
          tr("Write the autonomous launch token to EEPROM while USB is connected."),
          tr("Save Auto Mode") },
        { tr("Disconnect and unplug the USB cable"),
          tr("Close the Serial port safely before unplugging USB from the robot."),
          tr("Disconnect USB") },
        { tr("Verify battery power for Arduino and motors"),
          tr("Confirm battery power supplies both the Arduino and motors without USB."),
          tr("Verified") },
        { tr("Switch ON battery power on an open floor"),
          tr("On power-up, the firmware waits 5 seconds before starting obstacle avoidance."),
          tr("Finish") },
    };
    for (int i = 0; i < 5; ++i) {
        AutoStep step;
        step.row = new QFrame;
        auto* r = new QHBoxLayout(step.row);
        r->setContentsMargins(14, 10, 14, 10);
        r->setSpacing(14);
        step.dot = text(QString::number(i + 1), "sdot");
        step.dot->setFixedSize(30, 30);
        step.dot->setAlignment(Qt::AlignCenter);
        r->addWidget(step.dot);
        auto* t = new QVBoxLayout;
        t->setSpacing(1);
        auto* title = text(steps[i][0], "title");
        title->setStyleSheet("font-size: 15px;");
        t->addWidget(title);
        t->addWidget(text(steps[i][1], "muted", true));
        r->addLayout(t, 1);
        step.action = steps[i][2];
        step.button = button(step.action, "small");
        r->addWidget(step.button);
        connect(step.button, &QPushButton::clicked, this, &RobotControlWindow::autoNext);
        m->addWidget(step.row);
        autoSteps_.append(step);
    }
    m->addStretch();
    row->addWidget(main, 1);

    auto* side = new QVBoxLayout;
    side->setSpacing(16);
    auto* warn = card("warn");
    warn->setFixedWidth(280);
    auto* wl = new QVBoxLayout(warn);
    wl->setContentsMargins(22, 20, 22, 20);
    wl->setSpacing(8);
    wl->addWidget(text(tr("Safety Notice"), "warnTitle"));
    wl->addWidget(text(tr("Place the robot on an open floor with front and rear clearance, away from table edges and stairs. After unplugging USB, the app cannot send STOP; use the battery switch to halt the robot."), "warnBody", true));
    side->addWidget(warn);

    auto* progress = card();
    progress->setFixedWidth(280);
    auto* pl = new QVBoxLayout(progress);
    pl->setContentsMargins(22, 20, 22, 20);
    pl->setSpacing(6);
    pl->addWidget(text(tr("Setup Progress"), "muted"));
    autoProgress_ = text(QString(), "h2", true);
    pl->addWidget(autoProgress_);
    auto* track = new QFrame;
    track->setFixedHeight(8);
    track->setStyleSheet("background: #E5E7EB; border-radius: 4px; border: none;");
    autoBar_ = new QFrame(track);
    autoBar_->setStyleSheet("background: #16A34A; border-radius: 4px; border: none;");
    pl->addWidget(track);
    side->addWidget(progress);

    autoDone_ = button(tr("Back to Start"), "primary");
    autoDone_->setFixedWidth(280);
    side->addWidget(autoDone_);
    side->addStretch();
    autoBack_ = button(tr("Back to Mode Selection"), "secondary");
    autoBack_->setFixedWidth(280);
    side->addWidget(autoBack_);
    row->addLayout(side);

    connect(autoBack_, &QPushButton::clicked, this, &RobotControlWindow::backToMode);
    connect(autoDone_, &QPushButton::clicked, this, [this] {
        autoStep_ = 0;
        if (autoState_ == AutoState::Saved) setAutoState(AutoState::Unverified);
        refreshPorts();
        showPage(ConnectPage);
    });
    return w;
}

QPushButton* RobotControlWindow::addDirection(const QString& label, const char* name, char direction)
{
    auto* b = button(label, "key");
    b->setObjectName(name);
    b->setEnabled(false);
    connect(b, &QPushButton::pressed, this, [this, direction] { move(direction); });
    connect(b, &QPushButton::released, this, &RobotControlWindow::release);
    return b;
}

// ===========================================================================
// State-driven UI updates
// ===========================================================================

void RobotControlWindow::showPage(Page p)
{
    pages_->setCurrentIndex(p);
    updateStepper(p >= DrivePage ? 2 : int(p));
    updateWarnings();
    if (p == DrivePage) updateDriveStatus();
    if (p == AutoPage) updateAutoSteps();
}

void RobotControlWindow::updateStepper(int active)
{
    for (int i = 0; i < 3; ++i) {
        const char* s = i < active ? "done" : (i == active ? "active" : "todo");
        stepDot_[i]->setText(i < active ? "✓" : QString::number(i + 1));
        setProp(stepDot_[i], "state", s);
        setProp(stepText_[i], "state", s);
    }
}

void RobotControlWindow::updatePill()
{
    if (connected_ && verified_) {
        pill_->setText(tr("●  Connected · %1").arg(offline_ ? tr("Simulation") : transport_->portName()));
        setProp(pill_, "state", "on");
    } else if (connected_) {
        pill_->setText(tr("●  Connecting…"));
        setProp(pill_, "state", "wait");
    } else {
        pill_->setText(tr("●  Disconnected"));
        setProp(pill_, "state", "off");
    }
}

void RobotControlWindow::updateFoundCard()
{
    const bool found = ports_->count() > 0;
    foundIcon_->setText(found ? "✓" : "!");
    setProp(foundIcon_, "tone", found ? "green" : "gray");
    foundTitle_->setText(found ? tr("Serial Port Detected") : tr("No Serial Port Found"));
    foundSub_->setText(found ? ports_->currentText().simplified()
                             : tr("Plug in the USB cable and click \"Refresh\"."));
    otherPort_->setVisible(ports_->count() > 1);
}

void RobotControlWindow::updateWarnings()
{
    const bool warn = hasUnverifiedAuto();
    connectWarnCard_->setVisible(warn);
    if (warn) {
        connectWarnBody_->setText(
            storageError_
                ? tr("Unable to read or write the safety state file (QSettings). "
                     "Autonomous EEPROM state cannot be verified; Manual driving and Auto saving are locked.")
                : tr("A previous autonomous mode request (EEPROM) has not been verified as cleared. "
                     "Keep the battery switch OFF while connected over USB and inspect the physical robot."));
    }

    modeWarnCard_->setVisible(warn);
    if (warn) {
        if (storageError_) {
            modeWarnBody_->setText(
                tr("Safety state storage error (QSettings). "
                   "UI confirmation cannot bypass a storage failure; Manual control remains locked."));
        } else if (operatorSafetyConfirmed_) {
            modeWarnBody_->setText(
                tr("Operator confirmed physical safety inspection to unlock Manual control. "
                   "Note: the Serial protocol still cannot read back EEPROM state."));
        } else if (autoState_ == AutoState::CancelRequested) {
            modeWarnBody_->setText(
                tr("Cancel command (X) sent; waiting for IDLE response. Manual control is locked."));
        } else if (autoState_ == AutoState::CancelResponded) {
            modeWarnBody_->setText(
                tr("Cancel command (X) sent and IDLE received, but the protocol cannot read back EEPROM. "
                   "Inspect the physical robot before unlocking Manual control."));
        } else {
            modeWarnBody_->setText(
                tr("Autonomous EEPROM state has not been verified as cleared (for example after a timeout, missed PIN_READY, or disconnect). "
                   "Inspect the physical robot before unlocking Manual control."));
        }
        modeConfirmSafety_->setVisible(!storageError_ && !operatorSafetyConfirmed_ &&
                                       autoState_ != AutoState::CancelRequested);
    }
    const bool canDrive = connected_ && verified_ && !storageError_ && (!warn || operatorSafetyConfirmed_);
    startDriveBtn_->setEnabled(canDrive);
}

void RobotControlWindow::updateDriveStatus()
{
    const bool on = enable_->isChecked() && !batteryMode();
    QString s = tr("Idle");
    switch (direction_) {
    case 'U': s = tr("Forward ↑"); break;
    case 'D': s = tr("Reverse ↓"); break;
    case 'L': s = tr("Turn Left ←"); break;
    case 'R': s = tr("Turn Right →"); break;
    }
    driveStatus_->setText(on ? s : tr("Stopped"));
    setProp(driveStatus_, "idle", !on || direction_ == 'X');
    resume_->setVisible(!on && connected_ && verified_ && !storageError_ && (!hasUnverifiedAuto() || operatorSafetyConfirmed_));

    const QPair<const char*, char> keys[] = { {"up", 'U'}, {"down", 'D'}, {"left", 'L'}, {"right", 'R'} };
    for (const auto& k : keys) {
        if (auto* b = findChild<QPushButton*>(k.first)) setProp(b, "active", on && direction_ == k.second);
    }
}

void RobotControlWindow::updateAutoSteps()
{
    const bool saving = (autoState_ == AutoState::SavePending);
    const bool cancelling = (autoState_ == AutoState::CancelRequested);
    for (int i = 0; i < autoSteps_.size(); ++i) {
        const auto& st = autoSteps_[i];
        const char* s = i < autoStep_ ? "done" : (i == autoStep_ ? "active" : "todo");
        setProp(st.row, "srow", s);
        setProp(st.dot, "state", s);
        st.dot->setText(i < autoStep_ ? "✓" : QString::number(i + 1));
        st.row->setEnabled(i <= autoStep_ && !cancelling);
        st.button->setVisible(i == autoStep_);
        if (i == 1) {
            st.button->setEnabled(!saving && !cancelling && !storageError_);
            st.button->setText(saving ? tr("Saving…") : st.action);
        } else if (i == 2) {
            st.button->setEnabled(!cancelling);
            st.button->setText(connected_ ? st.action : tr("USB Unplugged"));
        } else {
            st.button->setEnabled(!cancelling);
        }
    }
    const int done = qMin(autoStep_, 5);
    if (storageError_) {
        autoProgress_->setText(tr("Storage Error · Auto Locked"));
    } else if (cancelling) {
        autoProgress_->setText(tr("Cancel command (X) sent…"));
    } else if (autoState_ == AutoState::CancelResponded) {
        autoProgress_->setText(tr("IDLE received · EEPROM unverified"));
    } else if (autoState_ == AutoState::Unverified) {
        autoProgress_->setText(tr("EEPROM state unverified"));
    } else if (done >= 5) {
        autoProgress_->setText(tr("5 / 5 setup steps complete"));
    } else {
        autoProgress_->setText(tr("%1 / 5 steps").arg(done));
    }
    autoBar_->setFixedSize(qMax(0, (280 - 44) * done / 5), 8);
    autoDone_->setVisible(done >= 5 && !cancelling);
    autoBack_->setEnabled(!cancelling);
    autoBack_->setText(cancelling ? tr("Waiting for cancel reply…")
                                  : (hasUnverifiedAuto()
                                         ? tr("Cancel (X) and Back")
                                         : tr("Back to Mode Selection")));
}

// ===========================================================================
// Screen actions
// ===========================================================================

void RobotControlWindow::confirmOperatorSafety()
{
    if (storageError_ || !hasUnverifiedAuto() || autoState_ == AutoState::CancelRequested) return;
    // Record physical safety acknowledgement to unlock Manual control;
    // never reset autoState_ to NotSaved because the protocol cannot read back EEPROM.
    operatorSafetyConfirmed_ = true;
    updateWarnings();
    status_->setText(tr("Manual control unlocked after physical safety confirmation · EEPROM remains unverified by protocol"));
}

void RobotControlWindow::startDriving()
{
    if (!connected_ || !verified_) { showPage(ConnectPage); return; }
    if (storageError_ || (hasUnverifiedAuto() && !operatorSafetyConfirmed_)) {
        updateWarnings();
        showPage(ModePage);
        status_->setText(storageError_
                             ? tr("Manual control is locked due to a safety state storage error (QSettings)")
                             : tr("Manual control is locked because autonomous EEPROM state is unverified"));
        return;
    }
    blockedKeys_ = pressedKeys_;
    if (batteryMode()) mode_->setCurrentIndex(0);
    showPage(DrivePage);
    if (!enable_->isChecked()) enable_->setChecked(true);
    updateDriveStatus();
}

void RobotControlWindow::openAuto()
{
    if (enable_->isChecked()) stop();
    saveCommandSent_ = false;
    mode_->setCurrentIndex(1);
    autoStep_ = 0;
    showPage(AutoPage);
    status_->setText(hasUnverifiedAuto()
                         ? tr("Autonomous setup · Note: previous autonomous request has not been verified as cleared")
                         : tr("Autonomous setup · Follow the checklist steps on the left"));
}

void RobotControlWindow::autoNext()
{
    if (autoState_ == AutoState::CancelRequested) return;
    if (autoStep_ == 1) {
        if (!connected_ || !verified_) {
            status_->setText(tr("Disconnected · Reconnect USB before saving autonomous mode"));
            return;
        }
        if (storageError_) {
            updateAutoSteps();
            status_->setText(tr("Safety state storage error · Auto command (B) not sent"));
            return;
        }
        if (autoState_ == AutoState::Saved) {
            autoStep_ = 2;
            updateAutoSteps();
            return;
        }
        if (!batteryMode()) mode_->setCurrentIndex(1);
        if (enable_->isChecked()) {
            QSignalBlocker blocker(enable_);
            enable_->setChecked(false);
        }
        enable_->setChecked(true);
        updateAutoSteps();
        return;
    }
    if (autoStep_ == 2 && connected_) {
        // Intentional disconnect prior to USB removal for battery autonomous launch: do not send 'X'.
        closeLink(tr("Safely disconnected · Unplug the USB cable and continue to step 4"), false);
    }
    autoStep_ = qMin(autoStep_ + 1, 5);
    updateAutoSteps();
}

void RobotControlWindow::backToMode()
{
    if (autoState_ == AutoState::CancelRequested) return;

    if (pages_->currentIndex() == AutoPage && hasUnverifiedAuto()) {
        saveCommandSent_ = false;
        if (autoState_ == AutoState::CancelResponded && connected_ && verified_) {
            showPage(ModePage);
            return;
        }
        if (!connected_ || !verified_) {
            autoTimer_.stop();
            setAutoState(AutoState::Unverified);
            updateAutoSteps();
            showPage(ConnectPage);
            status_->setText(tr("Cannot send cancel command because USB is disconnected · Robot EEPROM may still hold an autonomous request"));
            return;
        }

        autoTimer_.stop();
        if (enable_->isChecked()) {
            QSignalBlocker blocker(enable_);
            enable_->setChecked(false);
        }
        setAutoState(AutoState::CancelRequested);
        updateAutoSteps();
        status_->setText(tr("Cancel command (X) sent, waiting for IDLE response…"));
        if (!send('X')) return;
        autoTimer_.start(timings_.cancelTimeoutMs);
        if (offline_) QTimer::singleShot(0, this, [this] { firmwareReply("IDLE"); });
        return;
    }

    saveCommandSent_ = false;
    stop();
    if (connected_ && verified_) showPage(ModePage);
    else showPage(ConnectPage);
}

// ===========================================================================
// Control logic and Serial protocol handling
// ===========================================================================

void RobotControlWindow::changeMode()
{
    if (enable_->isChecked()) stop();
    updateControls();
}

void RobotControlWindow::changePermission(bool enabled)
{
    if (!enabled || !connected_ || !verified_ || !isActiveWindow()) {
        if (verified_) settle_.stop();
        release();
        repeat_.stop();
        blockedKeys_ = pressedKeys_;
        if (connected_ && verified_ &&
            autoState_ != AutoState::Saved && autoState_ != AutoState::SavePending) {
            if (!send('X')) return;
            status_->setText(tr("STOP command (X) sent"));
        }
        updateControls();
        return;
    }

    if (batteryMode()) {
        saveCommandSent_ = false;
        if (storageError_ || !persistAutoState(true, AutoState::SavePending)) {
            storageError_ = true;
            autoState_ = AutoState::Unverified;
            operatorSafetyConfirmed_ = false;
            {
                QSignalBlocker blocker(enable_);
                enable_->setChecked(false);
            }
            updateWarnings();
            updateControls();
            status_->setText(tr("Failed to persist safety state (QSettings) · Auto command (B) not sent; Manual control locked"));
            return;
        }
        autoState_ = AutoState::SavePending;
        operatorSafetyConfirmed_ = false;
        updateWarnings();
        status_->setText(tr("Sending autonomous save request (B) to EEPROM…"));
        if (!send('B')) return;
        saveCommandSent_ = true;
        autoTimer_.start(timings_.saveTimeoutMs);
        if (offline_) QTimer::singleShot(0, this, [this] { firmwareReply("PIN_READY"); });
        updateControls();
        return;
    }

    if (storageError_ || (hasUnverifiedAuto() && !operatorSafetyConfirmed_)) {
        QSignalBlocker blocker(enable_);
        enable_->setChecked(false);
        updateControls();
        return;
    }

    blockedKeys_ = pressedKeys_;
    if (!send('M')) return;
    repeat_.start();
    status_->setText(tr("Manual mode active · Hold arrow keys to drive, press Spacebar for Emergency Stop"));
    updateControls();
}

void RobotControlWindow::repeatDirection()
{
    if (!isActiveWindow() || !enable_->isChecked()) {
        stop();
        return;
    }
    if (direction_ != 'X') send(direction_);
}

void RobotControlWindow::waitFinished()
{
    if (!connected_) return;

    if (linkState_ == LinkState::BootWait) {
        if (offline_) {
            ready();
            return;
        }
        linkState_ = LinkState::HandshakeWait;
        handshakeProbeSent_ = false;
        status_->setText(tr("Verifying firmware handshake…"));
        if (!send('?')) return;
        handshakeProbeSent_ = true;
        settle_.start(timings_.handshakeTimeoutMs);
        return;
    }

    if (linkState_ == LinkState::HandshakeWait) {
        closeLink(tr("No response from robot · Check the serial port, USB cable, and ObstacleAvoidanceRobot.ino firmware"), false);
    }
}

void RobotControlWindow::autoTimeout()
{
    if (!connected_) return;

    if (autoState_ == AutoState::SavePending) {
        saveCommandSent_ = false;
        // Do not revert to NotSaved because 'B' was sent and EEPROM may hold the launch token.
        setAutoState(AutoState::Unverified);
        if (enable_->isChecked()) {
            QSignalBlocker blocker(enable_);
            enable_->setChecked(false);
        }
        updateAutoSteps();
        status_->setText(tr("Timed out waiting for PIN_READY · Firmware may have saved Auto to EEPROM. Keep USB connected to retry or send Cancel (X)."));
        return;
    }

    if (autoState_ == AutoState::CancelRequested) {
        setAutoState(AutoState::Unverified);
        updateAutoSteps();
        status_->setText(tr("Timed out waiting for IDLE reply · EEPROM state remains unverified. Check connection and retry."));
    }
}

void RobotControlWindow::readSerial()
{
    while (transport_->isOpen() && transport_->canReadLine()) {
        firmwareReply(transport_->readLine().trimmed());
    }
}

void RobotControlWindow::serialError(QSerialPort::SerialPortError error)
{
    if (connected_ && error != QSerialPort::NoError) {
        saveCommandSent_ = false;
        if (autoState_ == AutoState::SavePending || autoState_ == AutoState::CancelRequested) {
            setAutoState(AutoState::Unverified);
        }
        // Physical link drop (e.g. USB unplugged): do not write 'X'.
        closeLink(tr("Connection lost · %1").arg(transport_->errorString()), false);
    }
}

void RobotControlWindow::refreshPorts()
{
    const QString selected = ports_->currentData().toString();
    ports_->blockSignals(true);
    ports_->clear();
    int preferred = -1;
    if (offline_) ports_->addItem(tr("Simulation (no hardware required)"), QStringLiteral("offline"));
    else for (const auto& port : transport_->availablePorts()) {
        const QString d = port.description;
        if (preferred < 0 && (d.contains("Arduino", Qt::CaseInsensitive) || d.contains("CH340", Qt::CaseInsensitive)))
            preferred = ports_->count();
        ports_->addItem(d.isEmpty() ? port.portName : d + " · " + port.portName, port.portName);
    }
    if (ports_->findData(selected) >= 0) ports_->setCurrentIndex(ports_->findData(selected));
    else if (preferred >= 0) ports_->setCurrentIndex(preferred);
    ports_->blockSignals(false);
    connect_->setEnabled(ports_->count() > 0);
    updateFoundCard();
    if (ports_->count() == 0) status_->setText(tr("No serial ports found · Plug in the USB cable"));
    else if (!connected_) status_->setText(tr("Ready to connect"));
}

void RobotControlWindow::toggleConnection()
{
    if (connected_) {
        const bool preserveAutoEeprom = (autoState_ == AutoState::Saved ||
                                         autoState_ == AutoState::SavePending);
        closeLink(tr("Disconnected"), !preserveAutoEeprom);
        return;
    }
    if (!offline_) {
        if (!transport_->open(ports_->currentData().toString(), QSerialPort::Baud115200)) {
            status_->setText(tr("Failed to open port · %1 · Another tool (such as Arduino IDE) may be using it").arg(transport_->errorString()));
            return;
        }
    }
    connected_ = true;
    verified_ = false;
    handshakeProbeSent_ = false;
    saveCommandSent_ = false;
    operatorSafetyConfirmed_ = false;
    linkState_ = LinkState::BootWait;
    ports_->setEnabled(false);
    refresh_->setEnabled(false);
    connect_->setEnabled(false);
    connect_->setText(tr("Connecting…"));
    status_->setText(tr("Waiting for Arduino to initialize…"));
    updatePill();
    settle_.start(offline_ ? 0 : timings_.bootWaitMs);
}

void RobotControlWindow::closeLink(const QString& message, bool sendStop)
{
    settle_.stop();
    autoTimer_.stop();
    repeat_.stop();

    if (transport_->isOpen()) {
        if (sendStop && transport_->bytesToWrite() < 4) {
            transport_->write("X", 1);
            transport_->flush();
        }
        transport_->close();
    }

    connected_ = false;
    verified_ = false;
    handshakeProbeSent_ = false;
    saveCommandSent_ = false;
    operatorSafetyConfirmed_ = false;
    linkState_ = LinkState::Disconnected;
    direction_ = 'X';
    heldKey_ = 0;
    pressedKeys_.clear();
    blockedKeys_.clear();

    if (enable_->isChecked()) {
        QSignalBlocker blocker(enable_);
        enable_->setChecked(false);
    }

    ports_->setEnabled(true);
    refresh_->setEnabled(true);
    connect_->setEnabled(ports_->count() > 0);
    connect_->setText(tr("Connect Robot"));
    if (!message.isNull()) status_->setText(message);
    updatePill();
    updateWarnings();
    updateControls();

    if (pages_->currentIndex() == AutoPage &&
        (autoState_ == AutoState::Saved || autoState_ == AutoState::Unverified)) {
        updateAutoSteps();
    } else if (!message.isNull()) {
        showPage(ConnectPage);
    }
}

void RobotControlWindow::lockManual(const QString& statusMessage, bool sendStopX)
{
    repeat_.stop();
    direction_ = 'X';
    heldKey_ = 0;
    blockedKeys_ = pressedKeys_;

    if (enable_->isChecked()) {
        QSignalBlocker blocker(enable_);
        enable_->setChecked(false);
    }
    if (sendStopX && connected_ && verified_ &&
        autoState_ != AutoState::Saved && autoState_ != AutoState::SavePending) {
        if (!send('X')) return;
    }
    if (!statusMessage.isNull()) status_->setText(statusMessage);
    updateControls();
}

void RobotControlWindow::move(char direction)
{
    if (!connected_ || !verified_ || !enable_->isChecked() || batteryMode() || !isActiveWindow()) return;
    if (direction_ != 'X') { release(); return; }
    direction_ = direction;
    if (!send(direction_)) return;
    updateDriveStatus();
}

void RobotControlWindow::release()
{
    direction_ = 'X';
    heldKey_ = 0;
    if (connected_ && verified_ && enable_->isChecked() && !batteryMode()) send('S');
    updateDriveStatus();
}

void RobotControlWindow::stop()
{
    if (pages_->currentIndex() == AutoPage &&
        (autoState_ == AutoState::Saved || autoState_ == AutoState::SavePending)) {
        repeat_.stop();
        return;
    }
    lockManual(tr("Emergency STOP sent · Click \"Resume Driving\" to re-enable control"), true);
}

void RobotControlWindow::ready()
{
    settle_.stop();
    verified_ = true;
    linkState_ = LinkState::Ready;
    handshakeProbeSent_ = false;
    operatorSafetyConfirmed_ = false;

    if (hasUnverifiedAuto()) {
        // Attempt recovery cancel ('X') on reconnect, but never auto-clear the warning or unlock Manual.
        setAutoState(AutoState::CancelRequested);
        if (!send('X')) return;
        autoTimer_.start(timings_.cancelTimeoutMs);
        if (offline_) QTimer::singleShot(0, this, [this] { firmwareReply("IDLE"); });
        connect_->setText(tr("Connect Robot"));
        status_->setText(tr("Reconnected and sent Cancel (X) · Waiting for IDLE (EEPROM cannot be verified automatically)"));
    } else {
        connect_->setText(tr("Connect Robot"));
        status_->setText(offline_ ? tr("Simulation mode · Serial port disabled")
                                  : tr("Connected · Select an operating mode"));
    }
    updatePill();
    updateWarnings();
    updateControls();
    showPage(ModePage);
}

void RobotControlWindow::firmwareReply(const QByteArray& reply)
{
    if (!connected_) return;

    // Accept ROBOT_DUAL_V3 only after entering HandshakeWait and sending '?' in this connection.
    if (!verified_) {
        if (linkState_ == LinkState::HandshakeWait && handshakeProbeSent_ && reply == "ROBOT_DUAL_V3") {
            ready();
        }
        return;
    }

    if (autoState_ == AutoState::CancelRequested) {
        if (reply == "IDLE") {
            autoTimer_.stop();
            setAutoState(AutoState::CancelResponded);
            status_->setText(tr("Received IDLE after Cancel (X) · Note: protocol cannot verify that EEPROM was cleared"));
            updateAutoSteps();
            showPage(ModePage);
        }
        // Ignore stale PIN_READY and ROBOT_DUAL_V3; never treat any packet as proof that EEPROM was cleared.
        return;
    }

    if (reply == "PIN_READY") {
        if (pages_->currentIndex() == AutoPage &&
            autoState_ == AutoState::SavePending &&
            saveCommandSent_) {
            saveCommandSent_ = false;
            autoTimer_.stop();
            setAutoState(AutoState::Saved);
            autoStep_ = 2;
            if (enable_->isChecked()) {
                QSignalBlocker blocker(enable_);
                enable_->setChecked(false);
            }
            updateAutoSteps();
            status_->setText(offline_ ? tr("Simulation · Autonomous request recorded; click Step 3 to disconnect")
                                      : tr("Saved to EEPROM · Click Step 3 to disconnect before unplugging USB"));
            return;
        }
        // Unsolicited, duplicate, premature, or out-of-state PIN_READY:
        // never advance the checklist; preserve uncertainty warning if in CancelResponded.
        if (autoState_ == AutoState::CancelResponded) {
            setAutoState(AutoState::Unverified);
            status_->setText(tr("Unexpected PIN_READY received after IDLE · Checklist unchanged; EEPROM state unverified"));
        }
        return;
    }

    if (reply == "IDLE") {
        if (enable_->isChecked() && !batteryMode()) {
            // Fail-safe: never auto-resend 'M' after IDLE; lock Manual until key release and explicit resume.
            lockManual(tr("Manual control locked after IDLE response · Release keys and click \"Resume Driving\" to re-enable"), false);
        }
    }
}

bool RobotControlWindow::batteryMode() const
{
    return mode_->currentIndex() == 1;
}

void RobotControlWindow::updateControls()
{
    const bool manualReady = connected_ && verified_ && enable_->isChecked() && !batteryMode();
    for (const char* name : {"up", "down", "left", "right"}) {
        if (auto* b = findChild<QPushButton*>(name)) b->setEnabled(manualReady);
    }
    updateDriveStatus();
    if (pages_->currentIndex() == AutoPage) updateAutoSteps();
}

bool RobotControlWindow::send(char direction)
{
    if (!offline_ && (!transport_->isOpen() || transport_->bytesToWrite() >= 4 || transport_->write(&direction, 1) != 1)) {
        if (autoState_ == AutoState::SavePending || autoState_ == AutoState::CancelRequested) {
            setAutoState(AutoState::Unverified);
        }
        closeLink(tr("Failed to send command · Disconnected"), false);
        return false;
    }
    lastCmd_->setText(tr("Last sent at %1").arg(QTime::currentTime().toString("HH:mm:ss")));
    emit commandSent(QByteArray(1, direction));
    return true;
}

bool RobotControlWindow::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == this && (event->type() == QEvent::WindowDeactivate ||
                             event->type() == QEvent::Close)) ||
        (watched == qApp && event->type() == QEvent::ApplicationDeactivate)) {
        stop();
        pressedKeys_.clear();
        blockedKeys_.clear();
    }

    if (!isActiveWindow() || (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease))
        return false;
    auto* key = static_cast<QKeyEvent*>(event);
    char command;
    switch (key->key()) {
    case Qt::Key_Up: command = 'U'; break;
    case Qt::Key_Down: command = 'D'; break;
    case Qt::Key_Left: command = 'L'; break;
    case Qt::Key_Right: command = 'R'; break;
    case Qt::Key_Space:
        if (event->type() == QEvent::KeyPress) stop();
        return true;
    default: return false;
    }
    if (key->isAutoRepeat()) return true;
    if (event->type() == QEvent::KeyPress) {
        pressedKeys_.insert(key->key());
        if (blockedKeys_.contains(key->key())) return true;
        if (enable_->isChecked() && !batteryMode()) {
            move(command);
            if (direction_ != 'X') heldKey_ = key->key();
        }
    } else {
        pressedKeys_.remove(key->key());
        blockedKeys_.remove(key->key());
        if (heldKey_ == key->key()) release();
    }
    return true;
}
