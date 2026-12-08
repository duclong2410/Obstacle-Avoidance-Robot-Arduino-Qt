#include "manualwindow.h"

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

QString defaultStateFilePath(bool offline)
{
    if (offline) return QString();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) return QString();
    return dir + QStringLiteral("/auto_state.ini");
}

} // namespace

// ---------------------------------------------------------------------------
// Bảng màu và kiểu chữ (đổi ở đây là đổi toàn bộ giao diện)
// Xanh chủ đạo #1D4ED8 · Xanh lá (thành công) #16A34A · Đỏ (dừng) #DC2626
// Chữ chính #111827 · Chữ phụ #4B5563 / #6B7280 · Nền #F5F6F8
// ---------------------------------------------------------------------------
static const char* kStyle = R"(
QWidget { font-family: 'Be Vietnam Pro', 'Segoe UI'; font-size: 14px; color: #111827; }
ManualWindow, QStackedWidget, QWidget#page { background: #F5F6F8; }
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
QPushButton[kind="key"] { background: white; color: #374151; border: 1.5px solid #D1D5DB; border-bottom: 4px solid #D1D5DB; border-radius: 16px; font-size: 17px; min-width: 100px; min-height: 100px; }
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
// Dựng giao diện
// ===========================================================================

ManualWindow::ManualWindow(bool offline)
    : ManualWindow(offline, nullptr, Timings{}, defaultStateFilePath(offline))
{
}

ManualWindow::ManualWindow(bool offline, RobotTransport* transport, const Timings& timings,
                           const QString& stateFilePath)
    : timings_(timings),
      stateFilePath_(stateFilePath),
      transport_(transport ? transport : new QtSerialTransport(this)),
      offline_(offline)
{
    if (transport_->parent() == nullptr) transport_->setParent(this);

    setWindowTitle(tr("Robot tránh vật cản · Điều khiển"));
    setMinimumSize(960, 660);
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(kStyle);

    mode_ = new QComboBox(this);
    mode_->addItem(tr("Manual"));
    mode_->addItem(tr("Auto bằng pin"));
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

    status_ = new QLabel(tr("Chưa kết nối"));
    status_->setObjectName("status");
    status_->setWordWrap(true);
    root->addWidget(status_);

    repeat_.setInterval(timings_.repeatIntervalMs);
    settle_.setSingleShot(true);
    autoTimer_.setSingleShot(true);

    connect(&repeat_, &QTimer::timeout, this, &ManualWindow::repeatDirection);
    connect(&settle_, &QTimer::timeout, this, &ManualWindow::waitFinished);
    connect(&autoTimer_, &QTimer::timeout, this, &ManualWindow::autoTimeout);
    connect(transport_, &RobotTransport::readyRead, this, &ManualWindow::readSerial);
    connect(transport_, &RobotTransport::errorOccurred, this, &ManualWindow::serialError);
    connect(mode_, &QComboBox::currentIndexChanged, this, &ManualWindow::changeMode);
    connect(enable_, &QCheckBox::toggled, this, &ManualWindow::changePermission);

    loadPersistedAutoState();
    refreshPorts();
    updateWarnings();
    showPage(ConnectPage);
    updatePill();
    if (storageError_) {
        status_->setText(tr("Lỗi đọc tệp trạng thái an toàn (QSettings) · Lái tay bị khóa cho đến khi khắc phục"));
    } else if (hasUnverifiedAuto()) {
        status_->setText(tr("Cảnh báo: Yêu cầu tự chạy (EEPROM) từ phiên trước chưa được xác minh đã xóa"));
    }
    qApp->installEventFilter(this);
}

ManualWindow::~ManualWindow()
{
    qApp->removeEventFilter(this);
    const bool preserveAutoEeprom = (autoState_ == AutoState::Saved ||
                                     autoState_ == AutoState::SavePending);
    closeLink(QString(), !preserveAutoEeprom);
}

void ManualWindow::loadPersistedAutoState()
{
    if (stateFilePath_.isEmpty()) {
        if (!offline_) {
            storageError_ = true;
            autoState_ = AutoState::Unverified;
            operatorSafetyConfirmed_ = false;
        }
        return;
    }

    const QFileInfo fi(stateFilePath_);
    if (!fi.exists()) {
        // Lần chạy đầu bình thường: tệp chưa tồn tại.
        return;
    }

    if (fi.isDir()) {
        storageError_ = true;
        autoState_ = AutoState::Unverified;
        operatorSafetyConfirmed_ = false;
        return;
    }

    QFile probe(stateFilePath_);
    if (!probe.open(QIODevice::ReadOnly)) {
        storageError_ = true;
        autoState_ = AutoState::Unverified;
        operatorSafetyConfirmed_ = false;
        return;
    }
    const QByteArray raw = probe.readAll();
    probe.close();

    QSettings settings(stateFilePath_, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        storageError_ = true;
        autoState_ = AutoState::Unverified;
        operatorSafetyConfirmed_ = false;
        return;
    }

    if (!settings.contains(QStringLiteral("auto_unverified"))) {
        if (!raw.trimmed().isEmpty()) {
            storageError_ = true;
            autoState_ = AutoState::Unverified;
            operatorSafetyConfirmed_ = false;
        }
        return;
    }

    const QVariant v = settings.value(QStringLiteral("auto_unverified"));
    const QString s = v.toString().trimmed().toLower();
    if (v.metaType().id() == QMetaType::Bool || s == QLatin1String("true") || s == QLatin1String("1")) {
        if (v.toBool()) {
            autoState_ = AutoState::Unverified;
            operatorSafetyConfirmed_ = false;
        }
        return;
    }
    if (s == QLatin1String("false") || s == QLatin1String("0")) {
        return;
    }

    // Giá trị không hợp lệ -> fail closed.
    storageError_ = true;
    autoState_ = AutoState::Unverified;
    operatorSafetyConfirmed_ = false;
}

bool ManualWindow::persistAutoState(bool unverifiedFlag, AutoState stateValue)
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

bool ManualWindow::setAutoState(AutoState next)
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

QWidget* ManualWindow::buildHeader()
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
    row->addWidget(text(tr("Robot tránh vật cản"), "brand"));
    row->addStretch();

    const QString names[3] = { tr("Kết nối"), tr("Chọn chế độ"), tr("Điều khiển") };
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

// --- Màn hình 1: Kết nối -----------------------------------------------------
QWidget* ManualWindow::buildConnectPage()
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
    head->addWidget(text(tr("Kết nối với robot"), "h1"));
    head->addWidget(text(tr("Làm theo 2 bước dưới đây. Chỉ mất vài giây."), "lead", true));
    left->addLayout(head);

    const QString titles[2] = { tr("Cắm cáp USB từ robot vào máy tính"), tr("Bấm nút “Kết nối robot”") };
    const QString subs[2] = { tr("Đèn nhỏ trên mạch Arduino sẽ sáng lên."),
                              tr("App ưu tiên cổng Arduino/CH340 và xác minh phản hồi từ robot.") };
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
    cw->addWidget(text(tr("Cảnh báo trạng thái Auto (EEPROM)"), "warnTitle"));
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

    connect_ = button(tr("Kết nối robot"), "primary");
    col->addWidget(connect_);

    auto* links = new QHBoxLayout;
    otherPort_ = button(tr("Chọn cổng khác"), "link");
    refresh_ = button(tr("Tìm lại"), "link");
    links->addStretch();
    links->addWidget(otherPort_);
    links->addWidget(refresh_);
    links->addStretch();
    col->addLayout(links);

    auto* line = new QFrame;
    line->setFixedHeight(1);
    line->setStyleSheet("background: #E5E7EB; border: none;");
    col->addWidget(line);

    col->addWidget(text(tr("Không thấy robot?"), "title"));
    col->addWidget(text(tr("• Rút cáp ra cắm lại, hoặc thử cáp USB khác\n"
                           "• Kiểm tra robot đã nạp chương trình RobotTichHop"), "body", true));

    auto* right = new QVBoxLayout;
    right->addStretch();
    right->addWidget(box);
    right->addStretch();
    row->addLayout(right, 1);

    connect(connect_, &QPushButton::clicked, this, &ManualWindow::toggleConnection);
    connect(refresh_, &QPushButton::clicked, this, &ManualWindow::refreshPorts);
    connect(otherPort_, &QPushButton::clicked, this, [this] { ports_->setVisible(!ports_->isVisible()); });
    connect(ports_, &QComboBox::currentIndexChanged, this, &ManualWindow::updateFoundCard);
    return w;
}

// --- Màn hình 2: Chọn chế độ ---------------------------------------------------
QWidget* ManualWindow::buildModePage()
{
    auto* w = page();
    auto* col = new QVBoxLayout(w);
    col->setContentsMargins(56, 36, 56, 36);
    col->setSpacing(22);
    auto* head = new QVBoxLayout;
    head->setSpacing(6);
    head->addWidget(text(tr("Bạn muốn robot làm gì?"), "h1"));
    head->addWidget(text(tr("Chọn một trong hai cách. Bạn có thể đổi lại bất cứ lúc nào."), "lead", true));
    col->addLayout(head);

    modeWarnCard_ = card("warn");
    auto* mw = new QHBoxLayout(modeWarnCard_);
    mw->setContentsMargins(20, 14, 20, 14);
    mw->setSpacing(16);
    auto* mwt = new QVBoxLayout;
    mwt->setSpacing(4);
    mwt->addWidget(text(tr("Trạng thái EEPROM Auto chưa được xác minh"), "warnTitle"));
    modeWarnBody_ = text(QString(), "warnBody", true);
    mwt->addWidget(modeWarnBody_);
    mw->addLayout(mwt, 1);
    modeConfirmSafety_ = button(tr("Tôi đã kiểm tra an toàn thực tế"), "secondary");
    connect(modeConfirmSafety_, &QPushButton::clicked, this, &ManualWindow::confirmOperatorSafety);
    mw->addWidget(modeConfirmSafety_, 0, Qt::AlignVCenter);
    modeWarnCard_->hide();
    col->addWidget(modeWarnCard_);

    auto* row = new QHBoxLayout;
    row->setSpacing(24);
    struct Option { QString icon, tone, title, body, note, action; const char* kind; };
    const Option options[2] = {
        { "↑↓", "blue", tr("Lái bằng bàn phím"),
          tr("Giữ phím mũi tên để gửi lệnh chạy. Nhả phím là gửi lệnh dừng."),
          tr("Cần giữ cáp USB khi chạy"), tr("Bắt đầu lái"), "primary" },
        { "◎", "amber", tr("Tự chạy tránh vật cản"),
          tr("Lưu chế độ tự chạy vào EEPROM, rút USB và cấp nguồn pin độc lập cho Arduino và motor."),
          tr("Có hướng dẫn từng bước"), tr("Chuẩn bị tự chạy"), "secondary" },
    };
    for (int i = 0; i < 2; ++i) {
        auto* box = card("mode");
        auto* c = new QVBoxLayout(box);
        c->setContentsMargins(28, 28, 28, 28);
        c->setSpacing(14);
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
            connect(go, &QPushButton::clicked, this, &ManualWindow::startDriving);
        } else {
            connect(go, &QPushButton::clicked, this, &ManualWindow::openAuto);
        }
    }
    col->addLayout(row);

    auto* bottom = new QHBoxLayout;
    auto* disconnect = button(tr("Ngắt kết nối"), "link");
    connect(disconnect, &QPushButton::clicked, this, &ManualWindow::toggleConnection);
    bottom->addStretch();
    bottom->addWidget(disconnect);
    col->addLayout(bottom);
    col->addStretch();
    return w;
}

// --- Màn hình 3a: Lái bằng bàn phím -------------------------------------------
QWidget* ManualWindow::buildDrivePage()
{
    auto* w = page();
    auto* row = new QHBoxLayout(w);
    row->setContentsMargins(40, 32, 40, 32);
    row->setSpacing(24);

    auto* main = card();
    auto* m = new QVBoxLayout(main);
    m->setContentsMargins(32, 28, 32, 24);
    m->setSpacing(6);
    m->addWidget(text(tr("Lái bằng bàn phím"), "h1"));
    m->addWidget(text(tr("Giữ một phím mũi tên trên bàn phím, hoặc giữ nút bên dưới. Nhả ra sẽ gửi lệnh dừng."), "body", true));
    m->addStretch();

    auto* keys = new QGridLayout;
    keys->setSpacing(10);
    keys->addWidget(addDirection(tr("↑\nTiến"), "up", 'U'), 0, 1);
    keys->addWidget(addDirection(tr("←\nTrái"), "left", 'L'), 1, 0);
    keys->addWidget(addDirection(tr("↓\nLùi"), "down", 'D'), 1, 1);
    keys->addWidget(addDirection(tr("→\nPhải"), "right", 'R'), 1, 2);
    auto* keysRow = new QHBoxLayout;
    keysRow->addStretch();
    keysRow->addLayout(keys);
    keysRow->addStretch();
    m->addLayout(keysRow);
    m->addStretch();
    m->addWidget(text(tr("Lưu ý: app chỉ gửi lệnh điều khiển khi cửa sổ này đang ở phía trước."), "muted", true));
    row->addWidget(main, 1);

    auto* side = new QVBoxLayout;
    side->setSpacing(16);
    auto* state = card();
    state->setFixedWidth(300);
    auto* s = new QVBoxLayout(state);
    s->setContentsMargins(24, 22, 24, 22);
    s->setSpacing(4);
    s->addWidget(text(tr("Lệnh điều khiển"), "muted"));
    driveStatus_ = text(QString(), "big");
    s->addWidget(driveStatus_);
    lastCmd_ = text(tr("Chưa gửi lệnh nào"), "muted");
    s->addWidget(lastCmd_);
    resume_ = button(tr("Tiếp tục lái"), "small");
    s->addSpacing(6);
    s->addWidget(resume_);
    side->addWidget(state);

    auto* halt = button(tr("Dừng khẩn cấp\n(phím Space)"), "danger");
    halt->setFixedWidth(300);
    side->addWidget(halt);
    side->addStretch();

    auto* change = button(tr("Đổi chế độ"), "secondary");
    change->setFixedWidth(300);
    side->addWidget(change);
    auto* disconnect = button(tr("Ngắt kết nối"), "link");
    side->addWidget(disconnect, 0, Qt::AlignHCenter);
    row->addLayout(side);

    connect(halt, &QPushButton::clicked, this, &ManualWindow::stop);
    connect(resume_, &QPushButton::clicked, this, &ManualWindow::startDriving);
    connect(change, &QPushButton::clicked, this, &ManualWindow::backToMode);
    connect(disconnect, &QPushButton::clicked, this, &ManualWindow::toggleConnection);
    return w;
}

// --- Màn hình 3b: Chuẩn bị tự chạy --------------------------------------------
QWidget* ManualWindow::buildAutoPage()
{
    auto* w = page();
    auto* row = new QHBoxLayout(w);
    row->setContentsMargins(40, 28, 40, 28);
    row->setSpacing(24);

    auto* main = card();
    auto* m = new QVBoxLayout(main);
    m->setContentsMargins(28, 24, 28, 24);
    m->setSpacing(6);
    m->addWidget(text(tr("Chuẩn bị cho robot tự chạy"), "h1"));
    m->addWidget(text(tr("Làm lần lượt 5 bước. Bước nào xong sẽ được đánh dấu xanh."), "body", true));
    m->addSpacing(6);

    const QString steps[5][3] = {
        { tr("Tắt công tắc nguồn pin"), tr("Đảm bảo nguồn pin đã tắt trước khi chuẩn bị khi vẫn cắm USB."), tr("Đã tắt") },
        { tr("Bấm “Lưu chế độ tự chạy”"), tr("Ghi yêu cầu tự chạy vào EEPROM khi vẫn còn kết nối USB."), tr("Lưu chế độ tự chạy") },
        { tr("Ngắt kết nối và rút cáp USB"), tr("Bấm nút để đóng cổng Serial an toàn trước khi rút cáp USB khỏi robot."), tr("Ngắt kết nối & đã rút") },
        { tr("Kiểm tra nguồn pin cho Arduino và motor"), tr("Đảm bảo cấu hình nguồn pin thực tế trên mạch cấp điện cho cả Arduino và motor khi không có USB."), tr("Đã kiểm tra") },
        { tr("Bật công tắc pin trên sàn trống"), tr("Khi cấp nguồn, firmware chờ 5 giây rồi tự chạy tránh vật cản."), tr("Hoàn tất") },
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
        connect(step.button, &QPushButton::clicked, this, &ManualWindow::autoNext);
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
    wl->addWidget(text(tr("Lưu ý an toàn"), "warnTitle"));
    wl->addWidget(text(tr("Đặt robot trên sàn thoáng cả phía trước và sau, xa mép bàn và cầu thang. Sau khi rút USB, app không thể gửi STOP; muốn dừng hãy tắt công tắc pin."), "warnBody", true));
    side->addWidget(warn);

    auto* progress = card();
    progress->setFixedWidth(280);
    auto* pl = new QVBoxLayout(progress);
    pl->setContentsMargins(22, 20, 22, 20);
    pl->setSpacing(6);
    pl->addWidget(text(tr("Tiến độ chuẩn bị"), "muted"));
    autoProgress_ = text(QString(), "h2", true);
    pl->addWidget(autoProgress_);
    auto* track = new QFrame;
    track->setFixedHeight(8);
    track->setStyleSheet("background: #E5E7EB; border-radius: 4px; border: none;");
    autoBar_ = new QFrame(track);
    autoBar_->setStyleSheet("background: #16A34A; border-radius: 4px; border: none;");
    pl->addWidget(track);
    side->addWidget(progress);

    autoDone_ = button(tr("Về màn hình đầu"), "primary");
    autoDone_->setFixedWidth(280);
    side->addWidget(autoDone_);
    side->addStretch();
    autoBack_ = button(tr("Quay lại chọn chế độ"), "secondary");
    autoBack_->setFixedWidth(280);
    side->addWidget(autoBack_);
    row->addLayout(side);

    connect(autoBack_, &QPushButton::clicked, this, &ManualWindow::backToMode);
    connect(autoDone_, &QPushButton::clicked, this, [this] {
        autoStep_ = 0;
        if (autoState_ == AutoState::Saved) setAutoState(AutoState::Unverified);
        refreshPorts();
        showPage(ConnectPage);
    });
    return w;
}

QPushButton* ManualWindow::addDirection(const QString& label, const char* name, char direction)
{
    auto* b = button(label, "key");
    b->setObjectName(name);
    b->setEnabled(false);
    connect(b, &QPushButton::pressed, this, [this, direction] { move(direction); });
    connect(b, &QPushButton::released, this, &ManualWindow::release);
    return b;
}

// ===========================================================================
// Cập nhật giao diện theo trạng thái
// ===========================================================================

void ManualWindow::showPage(Page p)
{
    pages_->setCurrentIndex(p);
    updateStepper(p >= DrivePage ? 2 : int(p));
    updateWarnings();
    if (p == DrivePage) updateDriveStatus();
    if (p == AutoPage) updateAutoSteps();
}

void ManualWindow::updateStepper(int active)
{
    for (int i = 0; i < 3; ++i) {
        const char* s = i < active ? "done" : (i == active ? "active" : "todo");
        stepDot_[i]->setText(i < active ? "✓" : QString::number(i + 1));
        setProp(stepDot_[i], "state", s);
        setProp(stepText_[i], "state", s);
    }
}

void ManualWindow::updatePill()
{
    if (connected_ && verified_) {
        pill_->setText(tr("●  Đã kết nối · %1").arg(offline_ ? tr("Mô phỏng") : transport_->portName()));
        setProp(pill_, "state", "on");
    } else if (connected_) {
        pill_->setText(tr("●  Đang kết nối…"));
        setProp(pill_, "state", "wait");
    } else {
        pill_->setText(tr("●  Chưa kết nối"));
        setProp(pill_, "state", "off");
    }
}

void ManualWindow::updateFoundCard()
{
    const bool found = ports_->count() > 0;
    foundIcon_->setText(found ? "✓" : "!");
    setProp(foundIcon_, "tone", found ? "green" : "gray");
    foundTitle_->setText(found ? tr("Đã tìm thấy cổng nối") : tr("Chưa thấy cổng nối"));
    foundSub_->setText(found ? ports_->currentText().simplified()
                             : tr("Hãy cắm cáp USB rồi bấm “Tìm lại”."));
    otherPort_->setVisible(ports_->count() > 1);
}

void ManualWindow::updateWarnings()
{
    const bool warn = hasUnverifiedAuto();
    connectWarnCard_->setVisible(warn);
    if (warn) {
        connectWarnBody_->setText(
            storageError_
                ? tr("Lỗi đọc/ghi tệp trạng thái an toàn (QSettings). "
                     "Không thể xác minh trạng thái Auto (EEPROM); lái tay và lưu Auto đang bị khóa.")
                : tr("Yêu cầu tự chạy (EEPROM) từ trước chưa được xác minh đã xóa. "
                     "Giữ công tắc pin TẮT khi nối USB và kiểm tra an toàn robot thực tế."));
    }

    modeWarnCard_->setVisible(warn);
    if (warn) {
        if (storageError_) {
            modeWarnBody_->setText(
                tr("Lỗi lưu trữ trạng thái an toàn (QSettings). "
                   "Không thể dùng xác nhận giao diện để bỏ qua lỗi lưu trữ; lái tay đang bị khóa."));
        } else if (operatorSafetyConfirmed_) {
            modeWarnBody_->setText(
                tr("Người vận hành đã xác nhận kiểm tra an toàn thực tế để mở khóa lái tay. "
                   "Lưu ý: giao thức hiện tại vẫn không xác minh được EEPROM đã xóa."));
        } else if (autoState_ == AutoState::CancelRequested) {
            modeWarnBody_->setText(
                tr("Đã gửi lệnh hủy (X) và đang chờ phản hồi IDLE. Lái tay đang bị khóa."));
        } else if (autoState_ == AutoState::CancelResponded) {
            modeWarnBody_->setText(
                tr("Đã gửi lệnh hủy (X) và nhận phản hồi IDLE, nhưng giao thức không đọc lại được EEPROM. "
                   "Hãy kiểm tra an toàn robot thực tế trước khi mở khóa lái tay."));
        } else {
            modeWarnBody_->setText(
                tr("Yêu cầu Auto (EEPROM) chưa được xác minh đã xóa (có thể do hết thời gian chờ, mất PIN_READY hoặc ngắt kết nối). "
                   "Hãy kiểm tra an toàn robot thực tế trước khi mở khóa lái tay."));
        }
        modeConfirmSafety_->setVisible(!storageError_ && !operatorSafetyConfirmed_ &&
                                       autoState_ != AutoState::CancelRequested);
    }
    const bool canDrive = connected_ && verified_ && !storageError_ && (!warn || operatorSafetyConfirmed_);
    startDriveBtn_->setEnabled(canDrive);
}

void ManualWindow::updateDriveStatus()
{
    const bool on = enable_->isChecked() && !batteryMode();
    QString s = tr("Chờ lệnh");
    switch (direction_) {
    case 'U': s = tr("Tiến ↑"); break;
    case 'D': s = tr("Lùi ↓"); break;
    case 'L': s = tr("Rẽ trái ←"); break;
    case 'R': s = tr("Rẽ phải →"); break;
    }
    driveStatus_->setText(on ? s : tr("Đã ngừng"));
    setProp(driveStatus_, "idle", !on || direction_ == 'X');
    resume_->setVisible(!on && connected_ && verified_ && !storageError_ && (!hasUnverifiedAuto() || operatorSafetyConfirmed_));

    const QPair<const char*, char> keys[] = { {"up", 'U'}, {"down", 'D'}, {"left", 'L'}, {"right", 'R'} };
    for (const auto& k : keys) {
        if (auto* b = findChild<QPushButton*>(k.first)) setProp(b, "active", on && direction_ == k.second);
    }
}

void ManualWindow::updateAutoSteps()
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
            st.button->setText(saving ? tr("Đang lưu…") : st.action);
        } else if (i == 2) {
            st.button->setEnabled(!cancelling);
            st.button->setText(connected_ ? st.action : tr("Đã rút USB"));
        } else {
            st.button->setEnabled(!cancelling);
        }
    }
    const int done = qMin(autoStep_, 5);
    if (storageError_) {
        autoProgress_->setText(tr("Lỗi lưu trữ · Đã khóa Auto"));
    } else if (cancelling) {
        autoProgress_->setText(tr("Đã gửi lệnh hủy (X)…"));
    } else if (autoState_ == AutoState::CancelResponded) {
        autoProgress_->setText(tr("Đã nhận IDLE · Chưa xác minh EEPROM"));
    } else if (autoState_ == AutoState::Unverified) {
        autoProgress_->setText(tr("Trạng thái EEPROM chưa xác minh"));
    } else if (done >= 5) {
        autoProgress_->setText(tr("Hoàn tất 5 / 5 bước chuẩn bị"));
    } else {
        autoProgress_->setText(tr("%1 / 5 bước").arg(done));
    }
    autoBar_->setFixedSize(qMax(0, (280 - 44) * done / 5), 8);
    autoDone_->setVisible(done >= 5 && !cancelling);
    autoBack_->setEnabled(!cancelling);
    autoBack_->setText(cancelling ? tr("Đang chờ phản hồi hủy…")
                                  : (hasUnverifiedAuto()
                                         ? tr("Gửi lệnh hủy (X) & quay lại")
                                         : tr("Quay lại chọn chế độ")));
}

// ===========================================================================
// Hành động của các màn hình
// ===========================================================================

void ManualWindow::confirmOperatorSafety()
{
    if (storageError_ || !hasUnverifiedAuto() || autoState_ == AutoState::CancelRequested) return;
    // Ghi nhận xác nhận kiểm tra an toàn của người vận hành để mở khóa lái tay;
    // KHÔNG đặt autoState_ về NotSaved vì giao thức không đọc lại được EEPROM.
    operatorSafetyConfirmed_ = true;
    updateWarnings();
    status_->setText(tr("Đã mở khóa lái tay theo xác nhận an toàn thực tế · EEPROM vẫn chưa được xác minh qua giao thức"));
}

void ManualWindow::startDriving()
{
    if (!connected_ || !verified_) { showPage(ConnectPage); return; }
    if (storageError_ || (hasUnverifiedAuto() && !operatorSafetyConfirmed_)) {
        updateWarnings();
        showPage(ModePage);
        status_->setText(storageError_
                             ? tr("Lái tay đang bị khóa do lỗi đọc/ghi tệp trạng thái an toàn (QSettings)")
                             : tr("Lái tay đang bị khóa vì trạng thái Auto (EEPROM) chưa được xác minh"));
        return;
    }
    blockedKeys_ = pressedKeys_;
    if (batteryMode()) mode_->setCurrentIndex(0);
    showPage(DrivePage);
    if (!enable_->isChecked()) enable_->setChecked(true);
    updateDriveStatus();
}

void ManualWindow::openAuto()
{
    if (enable_->isChecked()) stop();
    saveCommandSent_ = false;
    mode_->setCurrentIndex(1);
    autoStep_ = 0;
    showPage(AutoPage);
    status_->setText(hasUnverifiedAuto()
                         ? tr("Chế độ tự chạy · Lưu ý: yêu cầu Auto trước đó chưa được xác minh đã xóa")
                         : tr("Chế độ tự chạy · Làm lần lượt các bước bên trái"));
}

void ManualWindow::autoNext()
{
    if (autoState_ == AutoState::CancelRequested) return;
    if (autoStep_ == 1) {
        if (!connected_ || !verified_) {
            status_->setText(tr("Mất kết nối · Hãy cắm lại USB và kết nối lại trước khi lưu"));
            return;
        }
        if (storageError_) {
            updateAutoSteps();
            status_->setText(tr("Lỗi lưu trữ trạng thái an toàn · Không gửi lệnh Auto (B)"));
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
        // Ngắt kết nối chủ động để rút USB chạy Auto bằng pin: không gửi lệnh X.
        closeLink(tr("Đã ngắt kết nối an toàn · Hãy rút cáp USB khỏi robot rồi chuyển sang bước 4"), false);
    }
    autoStep_ = qMin(autoStep_ + 1, 5);
    updateAutoSteps();
}

void ManualWindow::backToMode()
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
            status_->setText(tr("Không thể gửi lệnh hủy vì đã mất kết nối USB · EEPROM trên robot vẫn có thể còn lệnh tự chạy"));
            return;
        }

        autoTimer_.stop();
        if (enable_->isChecked()) {
            QSignalBlocker blocker(enable_);
            enable_->setChecked(false);
        }
        setAutoState(AutoState::CancelRequested);
        updateAutoSteps();
        status_->setText(tr("Đã gửi lệnh hủy (X), đang chờ phản hồi IDLE từ robot…"));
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
// Logic điều khiển & giao thức Serial
// ===========================================================================

void ManualWindow::changeMode()
{
    if (enable_->isChecked()) stop();
    updateControls();
}

void ManualWindow::changePermission(bool enabled)
{
    if (!enabled || !connected_ || !verified_ || !isActiveWindow()) {
        if (verified_) settle_.stop();
        release();
        repeat_.stop();
        blockedKeys_ = pressedKeys_;
        if (connected_ && verified_ &&
            autoState_ != AutoState::Saved && autoState_ != AutoState::SavePending) {
            if (!send('X')) return;
            status_->setText(tr("Đã gửi lệnh DỪNG (X)"));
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
            status_->setText(tr("Lỗi lưu trạng thái an toàn (QSettings) · Không gửi lệnh Auto (B), lái tay đã bị khóa"));
            return;
        }
        autoState_ = AutoState::SavePending;
        operatorSafetyConfirmed_ = false;
        updateWarnings();
        status_->setText(tr("Đang gửi yêu cầu lưu Auto (B) vào EEPROM…"));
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
    status_->setText(tr("Chế độ lái tay (Manual) · Giữ phím mũi tên để gửi lệnh, Space để dừng"));
    updateControls();
}

void ManualWindow::repeatDirection()
{
    if (!isActiveWindow() || !enable_->isChecked()) {
        stop();
        return;
    }
    if (direction_ != 'X') send(direction_);
}

void ManualWindow::waitFinished()
{
    if (!connected_) return;

    if (linkState_ == LinkState::BootWait) {
        if (offline_) {
            ready();
            return;
        }
        linkState_ = LinkState::HandshakeWait;
        handshakeProbeSent_ = false;
        status_->setText(tr("Đang xác minh phản hồi từ robot…"));
        if (!send('?')) return;
        handshakeProbeSent_ = true;
        settle_.start(timings_.handshakeTimeoutMs);
        return;
    }

    if (linkState_ == LinkState::HandshakeWait) {
        closeLink(tr("Không nhận được phản hồi từ robot · Kiểm tra đúng cổng, cáp USB và sketch RobotTichHop.ino"), false);
    }
}

void ManualWindow::autoTimeout()
{
    if (!connected_) return;

    if (autoState_ == AutoState::SavePending) {
        saveCommandSent_ = false;
        // Không quay về NotSaved vì lệnh B đã gửi và EEPROM có thể đã lưu yêu cầu Auto.
        setAutoState(AutoState::Unverified);
        if (enable_->isChecked()) {
            QSignalBlocker blocker(enable_);
            enable_->setChecked(false);
        }
        updateAutoSteps();
        status_->setText(tr("Hết thời gian chờ PIN_READY · Firmware có thể đã lưu Auto vào EEPROM. Giữ nguyên USB để thử lại hoặc gửi lệnh hủy (X)."));
        return;
    }

    if (autoState_ == AutoState::CancelRequested) {
        setAutoState(AutoState::Unverified);
        updateAutoSteps();
        status_->setText(tr("Hết thời gian chờ phản hồi hủy (IDLE) · Trạng thái EEPROM chưa được xác minh. Hãy kiểm tra kết nối và thử lại."));
    }
}

void ManualWindow::readSerial()
{
    while (transport_->isOpen() && transport_->canReadLine()) {
        firmwareReply(transport_->readLine().trimmed());
    }
}

void ManualWindow::serialError(QSerialPort::SerialPortError error)
{
    if (connected_ && error != QSerialPort::NoError) {
        saveCommandSent_ = false;
        if (autoState_ == AutoState::SavePending || autoState_ == AutoState::CancelRequested) {
            setAutoState(AutoState::Unverified);
        }
        // Mất kết nối vật lý (ví dụ rút USB): không gửi lệnh X.
        closeLink(tr("Mất kết nối với robot · %1").arg(transport_->errorString()), false);
    }
}

void ManualWindow::refreshPorts()
{
    const QString selected = ports_->currentData().toString();
    ports_->blockSignals(true);
    ports_->clear();
    int preferred = -1;
    if (offline_) ports_->addItem(tr("Mô phỏng (không cần robot)"), QStringLiteral("offline"));
    else for (const auto& port : transport_->availablePorts()) {
        const QString d = port.description;
        if (preferred < 0 && (d.contains("Arduino", Qt::CaseInsensitive) || d.contains("CH340", Qt::CaseInsensitive)))
            preferred = ports_->count();
        ports_->addItem(d.isEmpty() ? port.portName : d + " · " + tr("cổng ") + port.portName, port.portName);
    }
    if (ports_->findData(selected) >= 0) ports_->setCurrentIndex(ports_->findData(selected));
    else if (preferred >= 0) ports_->setCurrentIndex(preferred);
    ports_->blockSignals(false);
    connect_->setEnabled(ports_->count() > 0);
    updateFoundCard();
    if (ports_->count() == 0) status_->setText(tr("Chưa tìm thấy cổng nối · Hãy cắm cáp USB"));
    else if (!connected_) status_->setText(tr("Sẵn sàng kết nối"));
}

void ManualWindow::toggleConnection()
{
    if (connected_) {
        const bool preserveAutoEeprom = (autoState_ == AutoState::Saved ||
                                         autoState_ == AutoState::SavePending);
        closeLink(tr("Đã ngắt kết nối"), !preserveAutoEeprom);
        return;
    }
    if (!offline_) {
        if (!transport_->open(ports_->currentData().toString(), QSerialPort::Baud115200)) {
            status_->setText(tr("Không mở được cổng · %1 · Có thể Arduino IDE đang dùng cổng này").arg(transport_->errorString()));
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
    connect_->setText(tr("Đang kết nối…"));
    status_->setText(tr("Đang chờ robot khởi động…"));
    updatePill();
    settle_.start(offline_ ? 0 : timings_.bootWaitMs);
}

void ManualWindow::closeLink(const QString& message, bool sendStop)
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
    connect_->setText(tr("Kết nối robot"));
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

void ManualWindow::lockManual(const QString& statusMessage, bool sendStopX)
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

void ManualWindow::move(char direction)
{
    if (!connected_ || !verified_ || !enable_->isChecked() || batteryMode() || !isActiveWindow()) return;
    if (direction_ != 'X') { release(); return; }
    direction_ = direction;
    if (!send(direction_)) return;
    updateDriveStatus();
}

void ManualWindow::release()
{
    direction_ = 'X';
    heldKey_ = 0;
    if (connected_ && verified_ && enable_->isChecked() && !batteryMode()) send('S');
    updateDriveStatus();
}

void ManualWindow::stop()
{
    if (pages_->currentIndex() == AutoPage &&
        (autoState_ == AutoState::Saved || autoState_ == AutoState::SavePending)) {
        repeat_.stop();
        return;
    }
    lockManual(tr("Đã dừng (STOP) · Bấm “Tiếp tục lái” để kích hoạt lại"), true);
}

void ManualWindow::ready()
{
    settle_.stop();
    verified_ = true;
    linkState_ = LinkState::Ready;
    handshakeProbeSent_ = false;
    operatorSafetyConfirmed_ = false;

    if (hasUnverifiedAuto()) {
        // Thử gửi lệnh X khi kết nối lại, nhưng KHÔNG tự xóa cảnh báo hay mở khóa Manual.
        setAutoState(AutoState::CancelRequested);
        if (!send('X')) return;
        autoTimer_.start(timings_.cancelTimeoutMs);
        if (offline_) QTimer::singleShot(0, this, [this] { firmwareReply("IDLE"); });
        connect_->setText(tr("Kết nối robot"));
        status_->setText(tr("Đã kết nối lại và gửi lệnh hủy (X) · Chờ phản hồi IDLE (EEPROM chưa thể xác minh tự động)"));
    } else {
        connect_->setText(tr("Kết nối robot"));
        status_->setText(offline_ ? tr("Chế độ mô phỏng · Không dùng cổng Serial")
                                  : tr("Đã kết nối · Hãy chọn chế độ điều khiển"));
    }
    updatePill();
    updateWarnings();
    updateControls();
    showPage(ModePage);
}

void ManualWindow::firmwareReply(const QByteArray& reply)
{
    if (!connected_) return;

    // Chỉ chấp nhận ROBOT_DUAL_V3 sau khi phiên kết nối hiện tại đã vào HandshakeWait và gửi '?' thành công.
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
            status_->setText(tr("Đã nhận phản hồi IDLE sau lệnh hủy (X) · Lưu ý: giao thức không xác minh được EEPROM đã xóa"));
            updateAutoSteps();
            showPage(ModePage);
        }
        // Bỏ qua PIN_READY cũ và ROBOT_DUAL_V3; không coi bất kỳ gói nào là bằng chứng EEPROM đã xóa.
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
            status_->setText(offline_ ? tr("Mô phỏng · Đã ghi nhận yêu cầu tự chạy, hãy bấm ngắt kết nối ở bước 3")
                                      : tr("Đã lưu vào EEPROM · Bấm bước 3 để ngắt kết nối trước khi rút cáp USB"));
            return;
        }
        // Phản hồi PIN_READY không mong muốn / trùng lặp / trễ / sai trạng thái:
        // tuyệt đối không tiến bước checklist; duy trì cảnh báo chưa xác minh nếu ở CancelResponded.
        if (autoState_ == AutoState::CancelResponded) {
            setAutoState(AutoState::Unverified);
            status_->setText(tr("Nhận PIN_READY bất ngờ sau phản hồi IDLE · Không tiến bước checklist, trạng thái EEPROM chưa xác minh"));
        }
        return;
    }

    if (reply == "IDLE") {
        if (enable_->isChecked() && !batteryMode()) {
            // Fail-safe: không tự gửi lại M khi nhận IDLE; khóa Manual và yêu cầu nhả phím + bật lại chủ động.
            lockManual(tr("Đã khóa lái tay do nhận phản hồi IDLE · Nhả phím và bấm “Tiếp tục lái” để kích hoạt lại"), false);
        }
    }
}

bool ManualWindow::batteryMode() const
{
    return mode_->currentIndex() == 1;
}

void ManualWindow::updateControls()
{
    const bool manualReady = connected_ && verified_ && enable_->isChecked() && !batteryMode();
    for (const char* name : {"up", "down", "left", "right"}) {
        if (auto* b = findChild<QPushButton*>(name)) b->setEnabled(manualReady);
    }
    updateDriveStatus();
    if (pages_->currentIndex() == AutoPage) updateAutoSteps();
}

bool ManualWindow::send(char direction)
{
    if (!offline_ && (!transport_->isOpen() || transport_->bytesToWrite() >= 4 || transport_->write(&direction, 1) != 1)) {
        if (autoState_ == AutoState::SavePending || autoState_ == AutoState::CancelRequested) {
            setAutoState(AutoState::Unverified);
        }
        closeLink(tr("Lỗi gửi lệnh · Đã ngắt kết nối"), false);
        return false;
    }
    lastCmd_->setText(tr("Lệnh vừa gửi lúc %1").arg(QTime::currentTime().toString("HH:mm:ss")));
    emit commandSent(QByteArray(1, direction));
    return true;
}

bool ManualWindow::eventFilter(QObject* watched, QEvent* event)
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
