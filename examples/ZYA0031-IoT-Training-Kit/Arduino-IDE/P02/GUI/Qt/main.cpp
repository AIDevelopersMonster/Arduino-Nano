#include "protocol.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

static const char *kDefaultFqbn =
    "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200";

class LampWidget : public QWidget {
public:
    explicit LampWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedSize(64, 158); }
    void setBits(const std::string &bits) { bits_ = bits; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(rect(), QColor(31, 41, 51));
        bool r = bits_.size() == 3 && bits_[0] == '1';
        bool y = bits_.size() == 3 && bits_[1] == '1';
        bool g = bits_.size() == 3 && bits_[2] == '1';
        p.setPen(QPen(QColor(100, 116, 139), 1.5));
        p.setBrush(r ? QColor(239, 68, 68) : QColor(64, 16, 16));
        p.drawEllipse(11, 8, 42, 42);
        p.setBrush(y ? QColor(250, 204, 21) : QColor(64, 56, 16));
        p.drawEllipse(11, 58, 42, 42);
        p.setBrush(g ? QColor(34, 197, 94) : QColor(16, 56, 24));
        p.drawEllipse(11, 108, 42, 42);
    }
private:
    std::string bits_ = "000";
};

class LdrBarWidget : public QWidget {
public:
    explicit LdrBarWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(44); }
    void setData(int raw, int thDark, int thLight) {
        raw_ = raw; thDark_ = thDark; thLight_ = thLight; update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(248, 250, 252));
        const int pad = 12;
        const double pw = qMax(20, width() - 2 * pad);
        auto xOf = [&](int v) -> int {
            int c = qBound(0, v, 1023);
            return pad + static_cast<int>((c / 1023.0) * pw);
        };
        int xd = xOf(thDark_), xl = xOf(thLight_), xr = xOf(raw_);
        int h = height();
        p.fillRect(QRect(pad, 6, qMax(0, xd - pad), h - 20), QColor(254, 202, 202));
        p.fillRect(QRect(xd, 6, qMax(0, xl - xd), h - 20), QColor(254, 240, 138));
        p.fillRect(QRect(xl, 6, qMax(0, width() - pad - xl), h - 20), QColor(187, 247, 208));
        p.setPen(QColor(100, 116, 139));
        p.drawRect(QRect(pad, 6, static_cast<int>(pw), h - 20));

        p.setPen(QPen(QColor(185, 28, 28), 2)); p.drawLine(xd, 4, xd, h - 12);
        p.setPen(QPen(QColor(21, 128, 61), 2)); p.drawLine(xl, 4, xl, h - 12);
        p.setPen(QColor(185, 28, 28)); p.drawText(xd - 12, h - 2, QString::number(thDark_));
        p.setPen(QColor(21, 128, 61)); p.drawText(xl - 12, h - 2, QString::number(thLight_));

        p.setPen(QPen(QColor(15, 23, 42), 3)); p.drawLine(xr, 4, xr, h - 14);
        p.setBrush(QColor(2, 132, 199)); p.setPen(QColor(15, 23, 42));
        p.drawEllipse(xr - 5, 12, 10, 10);
    }
private:
    int raw_ = 0, thDark_ = 300, thLight_ = 450;
};

static QString findSketchDir(const QString &start) {
    QDir d(start);
    for (int i = 0; i < 5; ++i) {
        QString c1 = d.filePath("NANO_P02_NightSleep/NANO_P02_NightSleep.ino");
        if (QFileInfo::exists(c1)) return QFileInfo(c1).absolutePath();
        QString c2 = d.filePath("NANO_P02_NightSleep.ino");
        if (QFileInfo::exists(c2)) return d.absolutePath();
        if (!d.cdUp()) break;
    }
    return "";
}

static QString findAvrdudeConf(const QString &exe) {
    if (exe.isEmpty()) return "";
    QDir d(QFileInfo(exe).absolutePath());
    for (const QString &rel : {QString("avrdude.conf"), QString("../etc/avrdude.conf"), QString("../avrdude.conf")}) {
        QString full = QDir::cleanPath(d.filePath(rel));
        if (QFileInfo::exists(full)) return full;
    }
    return "";
}

static QString findAvrdudeInArduino15(const QString &pkg) {
    QString base = qEnvironmentVariable("LOCALAPPDATA");
    QString root = base.isEmpty()
        ? QDir::home().filePath(".arduino15/packages/" + pkg + "/tools/avrdude")
        : QDir(base).filePath("Arduino15/packages/" + pkg + "/tools/avrdude");
    QDir d(root);
    if (!d.exists()) return "";
    for (const QString &v : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        for (const QString &rel : {QString("bin/avrdude.exe"), QString("avrdude.exe"), QString("bin/avrdude"), QString("avrdude")}) {
            QString cand = d.filePath(v + "/" + rel);
            if (QFileInfo::exists(cand)) return cand;
        }
    }
    return "";
}

class MainWindow : public QMainWindow {
public:
    MainWindow() {
        setWindowTitle(QString::fromUtf8("KONTAKTS | NANO-P02 NIGHT/1 (C++ Qt)"));
        resize(1160, 800);

        auto *central = new QWidget(this);
        auto *rootLay = new QVBoxLayout(central);
        rootLay->setContentsMargins(0, 0, 0, 0);

        auto *hdr = new QWidget();
        hdr->setStyleSheet("background:#102a43; color:white;");
        auto *hLay = new QVBoxLayout(hdr);
        auto *ht = new QLabel("KONTAKTS  |  NANO-P02 NIGHT/1");
        ht->setStyleSheet("font-size:17px; font-weight:bold; color:white;");
        auto *hs = new QLabel(QString::fromUtf8("ZYA0031 · ATmega328PB (16 МГц) · Sleep (PWR_DOWN / IDLE OC1A) + WDT + ADC RG1 + I2C DS1307Z · C++/Qt"));
        hs->setStyleSheet("color:#bcccdc; font-size:11px;");
        hLay->addWidget(ht); hLay->addWidget(hs);
        rootLay->addWidget(hdr);

        auto *tabs = new QTabWidget();
        auto *wWork = new QWidget();
        auto *wFlash = new QWidget();
        tabs->addTab(wWork, QString::fromUtf8("  Работа, часы и калибровка (NIGHT/1)  "));
        tabs->addTab(wFlash, QString::fromUtf8("  Прошивка и инструменты  "));
        rootLay->addWidget(tabs, 1);

        buildWorkTab(wWork);
        buildFlashTab(wFlash);
        setCentralWidget(central);

        pollTimer_ = new QTimer(this);
        pollTimer_->setInterval(500);
        connect(pollTimer_, &QTimer::timeout, this, [this]{
            if (serial_.isOpen() && chkAutoPoll_->isChecked() && !st_.sleeping)
                sendCmd("SENSOR", true);
        });
        pollTimer_->start();

        refreshPorts();
        scanTools();
    }

    ~MainWindow() override {
        stopFlash();
        disconnectSerial();
    }

private:
    QSerialPort serial_;
    QByteArray rxBuf_;
    QProcess *proc_ = nullptr;
    QTimer *pollTimer_ = nullptr;
    bool reconnectAfter_ = false;
    night::NightState st_;
    int calLight_ = -1, calDark_ = -1;

    QComboBox *cbPort_, *cbFlashPort_;
    QLineEdit *edBaud_, *edCycles_, *edBase_, *edHold_, *edThDark_, *edThLight_, *edSimLdr_, *edWin1_, *edWin2_, *edSimH_, *edRaw_;
    QLineEdit *edCli_, *edIde_, *edDude_, *edDudeConf_, *edSketch_, *edHex_, *edFqbn_;
    QRadioButton *rbPwd_, *rbIdle_, *rbAnd_, *rbOr_, *rbLdr_, *rbRtc_;
    QCheckBox *chkBlink_, *chkBeep_, *chkAutoPoll_, *chkReconnect_;
    QPushButton *btnConn_;
    QLabel *lblStatus_, *lblOp_, *lblRun_, *lblPhase_, *lblSlp_, *lblNight_, *lblCyc_, *lblWdt_, *lblLdr_, *lblCal_, *lblRtc_, *lblRegs_;
    QLabel *lblCliSt_, *lblIdeSt_, *lblDudeSt_;
    LampWidget *lamp_;
    LdrBarWidget *ldrBar_;
    QPlainTextEdit *workLog_, *flashLog_;

    void buildWorkTab(QWidget *w) {
        auto *top = new QVBoxLayout(w);

        auto *gbConn = new QGroupBox(QString::fromUtf8("Подключение UART0 (115200 8N1)"));
        auto *cLay = new QHBoxLayout(gbConn);
        cbPort_ = new QComboBox(); cbPort_->setEditable(true); cbPort_->setMinimumWidth(96);
        auto *bRef = new QPushButton(QString::fromUtf8("Обновить"));
        edBaud_ = new QLineEdit("115200"); edBaud_->setFixedWidth(72);
        btnConn_ = new QPushButton(QString::fromUtf8("Подключить"));
        auto *bWake = new QPushButton(QString::fromUtf8("Разбудить UART"));
        auto *bDtr = new QPushButton(QString::fromUtf8("Сброс DTR"));
        lblStatus_ = new QLabel(QString::fromUtf8("Отключено"));
        cLay->addWidget(new QLabel(QString::fromUtf8("Порт:"))); cLay->addWidget(cbPort_); cLay->addWidget(bRef);
        cLay->addWidget(new QLabel("Baud:")); cLay->addWidget(edBaud_); cLay->addWidget(btnConn_);
        cLay->addWidget(bWake); cLay->addWidget(bDtr); cLay->addStretch(); cLay->addWidget(lblStatus_);
        top->addWidget(gbConn);

        connect(bRef, &QPushButton::clicked, this, [this]{ refreshPorts(); });
        connect(btnConn_, &QPushButton::clicked, this, [this]{ if (serial_.isOpen()) disconnectSerial(); else connectSerial(); });
        connect(bWake, &QPushButton::clicked, this, [this]{
            if (!serial_.isOpen()) return;
            sendBreakPulse(25);
            st_.sleeping = false;
            QTimer::singleShot(100, this, [this]{ if (serial_.isOpen()) sendCmd("SENSOR", false); });
        });
        connect(bDtr, &QPushButton::clicked, this, [this]{
            if (!serial_.isOpen()) return;
            serial_.setDataTerminalReady(false); QThread::msleep(120); serial_.setDataTerminalReady(true);
            workLog_->appendPlainText(QString::fromUtf8("# Импульс DTR отправлен"));
        });
        connect(&serial_, &QSerialPort::readyRead, this, [this]{ onReadyRead(); });

        auto *body = new QHBoxLayout();
        auto *left = new QVBoxLayout();
        auto *right = new QVBoxLayout();

        // Состояние
        auto *gbSt = new QGroupBox(QString::fromUtf8("Состояние контроллера (ATmega328PB)"));
        auto *sg = new QGridLayout(gbSt);
        lamp_ = new LampWidget();
        sg->addWidget(lamp_, 0, 0, 7, 1);
        lblOp_ = new QLabel("-"); lblRun_ = new QLabel("-"); lblPhase_ = new QLabel("-");
        lblSlp_ = new QLabel("-"); lblNight_ = new QLabel("-"); lblCyc_ = new QLabel("-");
        lblWdt_ = new QLabel("WDT=0 WAKES=0 T=0 ms");
        sg->addWidget(new QLabel(QString::fromUtf8("Режим:")), 0, 1); sg->addWidget(lblOp_, 0, 2);
        sg->addWidget(new QLabel(QString::fromUtf8("Состояние:")), 1, 1); sg->addWidget(lblRun_, 1, 2);
        sg->addWidget(new QLabel(QString::fromUtf8("Фаза:")), 2, 1); sg->addWidget(lblPhase_, 2, 2);
        sg->addWidget(new QLabel(QString::fromUtf8("Сон:")), 3, 1); sg->addWidget(lblSlp_, 3, 2);
        sg->addWidget(new QLabel(QString::fromUtf8("День/Ночь:")), 4, 1); sg->addWidget(lblNight_, 4, 2);
        sg->addWidget(new QLabel(QString::fromUtf8("Циклы:")), 5, 1); sg->addWidget(lblCyc_, 5, 2);
        sg->addWidget(lblWdt_, 6, 1, 1, 2);
        left->addWidget(gbSt);

        // Режим и сон
        auto *gbMode = new QGroupBox(QString::fromUtf8("Режим работы и энергосбережение"));
        auto *ml = new QVBoxLayout(gbMode);
        auto *mr1 = new QHBoxLayout();
        for (const QString &m : {"SMART", "AUTO", "NIGHT", "MANUAL"}) {
            auto *b = new QPushButton(m);
            connect(b, &QPushButton::clicked, this, [this, m]{ sendCmd("MODE " + m); });
            mr1->addWidget(b);
        }
        ml->addLayout(mr1);
        auto *mr2 = new QHBoxLayout();
        rbPwd_ = new QRadioButton(QString::fromUtf8("PWRDOWN (WDT 500 мс)")); rbPwd_->setChecked(true);
        rbIdle_ = new QRadioButton(QString::fromUtf8("IDLE (OC1A D9)"));
        connect(rbPwd_, &QRadioButton::clicked, this, [this]{ sendCmd("SLEEP PWRDOWN"); });
        connect(rbIdle_, &QRadioButton::clicked, this, [this]{ sendCmd("SLEEP IDLE"); });
        mr2->addWidget(rbPwd_); mr2->addWidget(rbIdle_);
        ml->addLayout(mr2);
        auto *mr3 = new QHBoxLayout();
        auto *bSlpNow = new QPushButton(QString::fromUtf8("Уснуть сейчас"));
        connect(bSlpNow, &QPushButton::clicked, this, [this]{
            chkAutoPoll_->setChecked(false);
            sendCmd("SLEEP NOW");
        });
        mr3->addWidget(bSlpNow);
        for (const QString &c : {"BTN", "NEXT", "GET", "REGS", "RESETCNT"}) {
            auto *b = new QPushButton(c);
            connect(b, &QPushButton::clicked, this, [this, c]{ sendCmd(c); });
            mr3->addWidget(b);
        }
        ml->addLayout(mr3);
        left->addWidget(gbMode);

        // Политика участия часов и фоторезистора
        auto *gbPol = new QGroupBox(QString::fromUtf8("Участие часов DS1307Z и фоторезистора RG1 (POLICY)"));
        auto *pl = new QVBoxLayout(gbPol);
        rbAnd_ = new QRadioButton(QString::fromUtf8("AND — Часы И Свет (ночь только когда темно и окно часов)")); rbAnd_->setChecked(true);
        rbOr_  = new QRadioButton(QString::fromUtf8("OR — Часы ИЛИ Свет (достаточно любого условия)"));
        rbLdr_ = new QRadioButton(QString::fromUtf8("LDR — Только фоторезистор RG1 (часы не участвуют)"));
        rbRtc_ = new QRadioButton(QString::fromUtf8("RTC — Только часы DS1307Z (фоторезистор не участвует)"));
        connect(rbAnd_, &QRadioButton::clicked, this, [this]{ sendCmd("POLICY AND"); });
        connect(rbOr_,  &QRadioButton::clicked, this, [this]{ sendCmd("POLICY OR"); });
        connect(rbLdr_, &QRadioButton::clicked, this, [this]{ sendCmd("POLICY LDR"); });
        connect(rbRtc_, &QRadioButton::clicked, this, [this]{ sendCmd("POLICY RTC"); });
        pl->addWidget(rbAnd_); pl->addWidget(rbOr_); pl->addWidget(rbLdr_); pl->addWidget(rbRtc_);
        left->addWidget(gbPol);

        // Параметры циклов
        auto *gbCyc = new QGroupBox(QString::fromUtf8("Параметры циклов после пробуждения"));
        auto *cl = new QVBoxLayout(gbCyc);
        auto *cr1 = new QHBoxLayout();
        edCycles_ = new QLineEdit("2"); edCycles_->setFixedWidth(36);
        edBase_ = new QLineEdit("1000"); edBase_->setFixedWidth(52);
        edHold_ = new QLineEdit("5000"); edHold_->setFixedWidth(56);
        cr1->addWidget(new QLabel("CYCLES:")); cr1->addWidget(edCycles_);
        cr1->addWidget(new QLabel("BASE:")); cr1->addWidget(edBase_);
        cr1->addWidget(new QLabel("HOLD:")); cr1->addWidget(edHold_);
        cl->addLayout(cr1);
        auto *cr2 = new QHBoxLayout();
        chkBlink_ = new QCheckBox("BLINK"); chkBlink_->setChecked(true);
        chkBeep_ = new QCheckBox("BEEP (JP7)");
        auto *bApCyc = new QPushButton(QString::fromUtf8("Применить"));
        connect(bApCyc, &QPushButton::clicked, this, [this]{
            sendCmd("CYCLES " + edCycles_->text().trimmed());
            sendCmd("BASE " + edBase_->text().trimmed());
            sendCmd("HOLD " + edHold_->text().trimmed());
            sendCmd(chkBlink_->isChecked() ? "BLINK 1" : "BLINK 0");
            sendCmd(chkBeep_->isChecked() ? "BEEP 1" : "BEEP 0");
        });
        cr2->addWidget(chkBlink_); cr2->addWidget(chkBeep_); cr2->addStretch(); cr2->addWidget(bApCyc);
        cl->addLayout(cr2);
        left->addWidget(gbCyc);
        left->addStretch();

        // Правая колонка: Калибровка LDR, Часы RTC, Лог
        auto *gbLdr = new QGroupBox(QString::fromUtf8("Проверка и калибровка фоторезистора RG1 (ADC0 / A0)"));
        auto *ll = new QVBoxLayout(gbLdr);
        auto *lr0 = new QHBoxLayout();
        lblLdr_ = new QLabel(QString::fromUtf8("RAW ADC0: —"));
        auto *bSens = new QPushButton(QString::fromUtf8("Опросить"));
        chkAutoPoll_ = new QCheckBox(QString::fromUtf8("Автоопрос SENSOR (500 мс)"));
        connect(bSens, &QPushButton::clicked, this, [this]{ sendCmd("SENSOR"); });
        lr0->addWidget(lblLdr_, 1); lr0->addWidget(bSens); lr0->addWidget(chkAutoPoll_);
        ll->addLayout(lr0);
        ldrBar_ = new LdrBarWidget();
        ll->addWidget(ldrBar_);
        auto *lr1 = new QHBoxLayout();
        auto *bMarkL = new QPushButton(QString::fromUtf8("1. Запомнить «Светло»"));
        auto *bMarkD = new QPushButton(QString::fromUtf8("2. Запомнить «Темно»"));
        auto *bCalc  = new QPushButton(QString::fromUtf8("3. Рассчитать и применить"));
        lblCal_ = new QLabel(QString::fromUtf8("Светло: — | Темно: —"));
        connect(bMarkL, &QPushButton::clicked, this, [this]{ calLight_ = st_.rawLdr > 0 ? st_.rawLdr : st_.ldrVal; updateCalLbl(); });
        connect(bMarkD, &QPushButton::clicked, this, [this]{ calDark_ = st_.rawLdr > 0 ? st_.rawLdr : st_.ldrVal; updateCalLbl(); });
        connect(bCalc, &QPushButton::clicked, this, [this]{
            if (calLight_ < 0 || calDark_ < 0) {
                QMessageBox::information(this, "LDR", QString::fromUtf8("Сначала запомните «Светло» и «Темно»."));
                return;
            }
            int td = 0, tl = 0; std::string msg;
            if (!night::calcLdrThresholds(calDark_, calLight_, td, tl, msg)) {
                QMessageBox::warning(this, "LDR", QString::fromStdString(msg));
                return;
            }
            edThDark_->setText(QString::number(td)); edThLight_->setText(QString::number(tl));
            sendCmd(QString("THRESH %1 %2").arg(td).arg(tl));
        });
        lr1->addWidget(bMarkL); lr1->addWidget(bMarkD); lr1->addWidget(bCalc); lr1->addStretch(); lr1->addWidget(lblCal_);
        ll->addLayout(lr1);
        auto *lr2 = new QHBoxLayout();
        edThDark_ = new QLineEdit("300"); edThDark_->setFixedWidth(48);
        edThLight_ = new QLineEdit("450"); edThLight_->setFixedWidth(48);
        auto *bTh = new QPushButton("THRESH");
        edSimLdr_ = new QLineEdit("150"); edSimLdr_->setFixedWidth(48);
        auto *bSimL = new QPushButton("SIM LDR");
        auto *bSimLOff = new QPushButton("OFF");
        connect(bTh, &QPushButton::clicked, this, [this]{ sendCmd("THRESH " + edThDark_->text().trimmed() + " " + edThLight_->text().trimmed()); });
        connect(bSimL, &QPushButton::clicked, this, [this]{ sendCmd("SIM LDR " + edSimLdr_->text().trimmed()); });
        connect(bSimLOff, &QPushButton::clicked, this, [this]{ sendCmd("SIM LDR OFF"); });
        lr2->addWidget(new QLabel("DARK:")); lr2->addWidget(edThDark_);
        lr2->addWidget(new QLabel("LIGHT:")); lr2->addWidget(edThLight_); lr2->addWidget(bTh);
        lr2->addSpacing(12); lr2->addWidget(new QLabel("SIM:")); lr2->addWidget(edSimLdr_);
        lr2->addWidget(bSimL); lr2->addWidget(bSimLOff); lr2->addStretch();
        ll->addLayout(lr2);
        right->addWidget(gbLdr);

        // Часы DS1307Z
        auto *gbRtc = new QGroupBox(QString::fromUtf8("Часы реального времени DS1307Z (I2C A4/A5)"));
        auto *rl = new QVBoxLayout(gbRtc);
        auto *rr1 = new QHBoxLayout();
        lblRtc_ = new QLabel("RTC: -");
        auto *bRtcGet = new QPushButton("RTC GET");
        auto *bRtcSync = new QPushButton(QString::fromUtf8("Синхронизировать с ПК"));
        auto *bSqw1 = new QPushButton("SQW 1Hz ON");
        auto *bSqw0 = new QPushButton("SQW OFF");
        connect(bRtcGet, &QPushButton::clicked, this, [this]{ sendCmd("RTC GET"); });
        connect(bRtcSync, &QPushButton::clicked, this, [this]{
            QDateTime now = QDateTime::currentDateTime();
            sendCmd(QString("RTC SET %1 %2 %3 %4 %5 %6")
                    .arg(now.date().year()).arg(now.date().month()).arg(now.date().day())
                    .arg(now.time().hour()).arg(now.time().minute()).arg(now.time().second()));
            QTimer::singleShot(150, this, [this]{ if (serial_.isOpen()) sendCmd("RTC GET"); });
        });
        connect(bSqw1, &QPushButton::clicked, this, [this]{ sendCmd("RTC SQW 1"); });
        connect(bSqw0, &QPushButton::clicked, this, [this]{ sendCmd("RTC SQW 0"); });
        rr1->addWidget(lblRtc_, 1); rr1->addWidget(bRtcGet); rr1->addWidget(bRtcSync); rr1->addWidget(bSqw1); rr1->addWidget(bSqw0);
        rl->addLayout(rr1);
        auto *rr2 = new QHBoxLayout();
        edWin1_ = new QLineEdit("22"); edWin1_->setFixedWidth(36);
        edWin2_ = new QLineEdit("6"); edWin2_->setFixedWidth(36);
        auto *bWin = new QPushButton("WINDOW");
        edSimH_ = new QLineEdit("23"); edSimH_->setFixedWidth(36);
        auto *bSimH = new QPushButton("SIM HOUR");
        auto *bSimHOff = new QPushButton("OFF");
        connect(bWin, &QPushButton::clicked, this, [this]{ sendCmd("WINDOW " + edWin1_->text().trimmed() + " " + edWin2_->text().trimmed()); });
        connect(bSimH, &QPushButton::clicked, this, [this]{ sendCmd("SIM HOUR " + edSimH_->text().trimmed()); });
        connect(bSimHOff, &QPushButton::clicked, this, [this]{ sendCmd("SIM HOUR OFF"); });
        rr2->addWidget(new QLabel(QString::fromUtf8("Ночное окно:"))); rr2->addWidget(edWin1_);
        rr2->addWidget(new QLabel("-")); rr2->addWidget(edWin2_); rr2->addWidget(bWin);
        rr2->addSpacing(12); rr2->addWidget(new QLabel("SIM H:")); rr2->addWidget(edSimH_);
        rr2->addWidget(bSimH); rr2->addWidget(bSimHOff); rr2->addStretch();
        rl->addLayout(rr2);
        right->addWidget(gbRtc);

        // Журнал
        auto *gbLog = new QGroupBox(QString::fromUtf8("Журнал UART0 (NIGHT/1)"));
        auto *lg = new QVBoxLayout(gbLog);
        lblRegs_ = new QLabel("REGS: -"); lblRegs_->setWordWrap(true);
        workLog_ = new QPlainTextEdit(); workLog_->setReadOnly(true);
        workLog_->setStyleSheet("background:#0f172a; color:#e2e8f0; font-family:Consolas,monospace;");
        auto *rrow = new QHBoxLayout();
        edRaw_ = new QLineEdit();
        auto *bSend = new QPushButton(QString::fromUtf8("Отправить"));
        auto *bSave = new QPushButton(QString::fromUtf8("Сохранить"));
        auto *bClr = new QPushButton(QString::fromUtf8("Очистить"));
        connect(edRaw_, &QLineEdit::returnPressed, this, [this]{ if (!edRaw_->text().trimmed().isEmpty()) { sendCmd(edRaw_->text().trimmed()); edRaw_->clear(); } });
        connect(bSend, &QPushButton::clicked, this, [this]{ if (!edRaw_->text().trimmed().isEmpty()) { sendCmd(edRaw_->text().trimmed()); edRaw_->clear(); } });
        connect(bSave, &QPushButton::clicked, this, [this]{ saveLog(workLog_, "p02_uart.log"); });
        connect(bClr, &QPushButton::clicked, workLog_, &QPlainTextEdit::clear);
        rrow->addWidget(new QLabel(QString::fromUtf8("Команда:"))); rrow->addWidget(edRaw_, 1); rrow->addWidget(bSend); rrow->addWidget(bSave); rrow->addWidget(bClr);
        lg->addWidget(lblRegs_); lg->addWidget(workLog_, 1); lg->addLayout(rrow);
        right->addWidget(gbLog, 1);

        body->addLayout(left);
        body->addLayout(right, 1);
        top->addLayout(body, 1);
    }

    void buildFlashTab(QWidget *w) {
        auto *top = new QVBoxLayout(w);
        auto *gbTools = new QGroupBox(QString::fromUtf8("Инструменты (arduino-cli / Arduino IDE / avrdude)"));
        auto *tg = new QGridLayout(gbTools);
        lblCliSt_ = new QLabel("..."); lblIdeSt_ = new QLabel("..."); lblDudeSt_ = new QLabel("...");
        edCli_ = new QLineEdit(); edIde_ = new QLineEdit(); edDude_ = new QLineEdit(); edDudeConf_ = new QLineEdit();
        auto *bRe = new QPushButton(QString::fromUtf8("Пересканировать"));
        tg->addWidget(new QLabel("arduino-cli:"), 0, 0); tg->addWidget(lblCliSt_, 0, 1); tg->addWidget(edCli_, 0, 2);
        tg->addWidget(new QLabel("Arduino IDE:"), 1, 0); tg->addWidget(lblIdeSt_, 1, 1); tg->addWidget(edIde_, 1, 2);
        tg->addWidget(new QLabel("avrdude:"), 2, 0); tg->addWidget(lblDudeSt_, 2, 1); tg->addWidget(edDude_, 2, 2);
        tg->addWidget(new QLabel("avrdude.conf:"), 3, 0); tg->addWidget(edDudeConf_, 3, 2); tg->addWidget(bRe, 3, 3);
        tg->setColumnStretch(2, 1);
        connect(bRe, &QPushButton::clicked, this, [this]{ scanTools(); });
        top->addWidget(gbTools);

        auto *gbCfg = new QGroupBox(QString::fromUtf8("Проект и порт"));
        auto *cg = new QGridLayout(gbCfg);
        edSketch_ = new QLineEdit(findSketchDir(QCoreApplication::applicationDirPath()));
        if (edSketch_->text().isEmpty()) edSketch_->setText(findSketchDir(QDir::currentPath()));
        edHex_ = new QLineEdit(); edFqbn_ = new QLineEdit(kDefaultFqbn);
        cbFlashPort_ = new QComboBox(); cbFlashPort_->setEditable(true);
        chkReconnect_ = new QCheckBox(QString::fromUtf8("Автоподключать после прошивки")); chkReconnect_->setChecked(true);
        cg->addWidget(new QLabel(QString::fromUtf8("Скетч:")), 0, 0); cg->addWidget(edSketch_, 0, 1);
        cg->addWidget(new QLabel("HEX:"), 1, 0); cg->addWidget(edHex_, 1, 1);
        cg->addWidget(new QLabel("FQBN:"), 2, 0); cg->addWidget(edFqbn_, 2, 1);
        auto *pr = new QHBoxLayout(); pr->addWidget(new QLabel("COM:")); pr->addWidget(cbFlashPort_); pr->addWidget(chkReconnect_); pr->addStretch();
        cg->addLayout(pr, 3, 0, 1, 2);
        top->addWidget(gbCfg);

        auto *act = new QHBoxLayout();
        auto *bComp = new QPushButton(QString::fromUtf8("Собрать"));
        auto *bCU = new QPushButton(QString::fromUtf8("Собрать и прошить"));
        auto *bIde = new QPushButton(QString::fromUtf8("Открыть в Arduino IDE"));
        auto *bUr = new QPushButton("avrdude Urclock -n");
        auto *bStop = new QPushButton(QString::fromUtf8("Стоп"));
        act->addWidget(bComp); act->addWidget(bCU); act->addWidget(bIde); act->addWidget(bUr); act->addStretch(); act->addWidget(bStop);
        top->addLayout(act);

        connect(bComp, &QPushButton::clicked, this, [this]{ runProc(edCli_->text(), {"compile", "--fqbn", edFqbn_->text().trimmed(), edSketch_->text().trimmed()}, false, false); });
        connect(bCU, &QPushButton::clicked, this, [this]{
            QString port = QString::fromStdString(night::normalizePort(cbFlashPort_->currentText().toStdString()));
            runProc(edCli_->text(), {"compile", "-u", "-p", port, "--fqbn", edFqbn_->text().trimmed(), edSketch_->text().trimmed()}, true, chkReconnect_->isChecked());
        });
        connect(bIde, &QPushButton::clicked, this, [this]{
            QString ide = edIde_->text().trimmed(), sk = edSketch_->text().trimmed();
            QString ino = QDir(sk).filePath(QFileInfo(sk).fileName() + ".ino");
            if (QFileInfo::exists(ide)) QProcess::startDetached(ide, {QFileInfo::exists(ino) ? ino : sk});
        });
        connect(bUr, &QPushButton::clicked, this, [this]{
            QString port = QString::fromStdString(night::normalizePort(cbFlashPort_->currentText().toStdString()));
            QStringList a; if (QFileInfo::exists(edDudeConf_->text().trimmed())) a << "-C" << edDudeConf_->text().trimmed();
            a << "-c" << "urclock" << "-p" << "m328pb" << "-P" << port << "-b" << "115200" << "-n" << "-v";
            runProc(edDude_->text(), a, true, false);
        });
        connect(bStop, &QPushButton::clicked, this, [this]{ stopFlash(); });

        flashLog_ = new QPlainTextEdit(); flashLog_->setReadOnly(true);
        flashLog_->setStyleSheet("background:#0f172a; color:#e2e8f0; font-family:Consolas,monospace;");
        top->addWidget(flashLog_, 1);
    }

    void updateCalLbl() {
        lblCal_->setText(QString::fromUtf8("Светло: %1 | Темно: %2")
            .arg(calLight_ >= 0 ? QString::number(calLight_) : "-")
            .arg(calDark_ >= 0 ? QString::number(calDark_) : "-"));
    }

    void refreshPorts() {
        QString cur = cbPort_->currentText();
        cbPort_->clear(); cbFlashPort_->clear();
        for (const auto &info : QSerialPortInfo::availablePorts()) {
            cbPort_->addItem(info.portName()); cbFlashPort_->addItem(info.portName());
        }
        if (!cur.isEmpty()) { cbPort_->setCurrentText(cur); cbFlashPort_->setCurrentText(cur); }
    }

    void connectSerial() {
        QString port = QString::fromStdString(night::normalizePort(cbPort_->currentText().toStdString()));
        cbPort_->setCurrentText(port); cbFlashPort_->setCurrentText(port);
        serial_.setPortName(port);
        serial_.setBaudRate(edBaud_->text().toInt());
        serial_.setDataBits(QSerialPort::Data8); serial_.setParity(QSerialPort::NoParity);
        serial_.setStopBits(QSerialPort::OneStop); serial_.setFlowControl(QSerialPort::NoFlowControl);
        if (!serial_.open(QIODevice::ReadWrite)) { QMessageBox::critical(this, "UART", serial_.errorString()); return; }
        serial_.setDataTerminalReady(true); serial_.setRequestToSend(true);
        btnConn_->setText(QString::fromUtf8("Отключить"));
        lblStatus_->setText(QString::fromUtf8("Подключено: ") + port);
        workLog_->appendPlainText(QString::fromUtf8("# Подключено к ") + port);
        QTimer::singleShot(1800, this, [this]{ if (serial_.isOpen()) sendCmd("SENSOR"); });
    }

    void disconnectSerial() {
        chkAutoPoll_->setChecked(false);
        if (serial_.isOpen()) {
            serial_.close();
            btnConn_->setText(QString::fromUtf8("Подключить"));
            lblStatus_->setText(QString::fromUtf8("Отключено"));
            workLog_->appendPlainText(QString::fromUtf8("# Отключено"));
        }
    }

    void sendBreakPulse(int ms = 25) {
        if (!serial_.isOpen()) return;
        serial_.setBreakEnabled(true);
        QThread::msleep(ms);
        serial_.setBreakEnabled(false);
        workLog_->appendPlainText(QString("> <UART_BREAK %1ms>").arg(ms));
    }

    void sendCmd(const QString &cmd, bool quiet = false) {
        if (!serial_.isOpen()) {
            if (!quiet) QMessageBox::information(this, "UART", QString::fromUtf8("Сначала подключитесь."));
            return;
        }
        QString c = cmd.trimmed();
        if (st_.sleeping && st_.sleepType == "PWRDOWN") {
            sendBreakPulse(25);
            st_.sleeping = false;
            QTimer::singleShot(90, this, [this, c, quiet]{
                if (!serial_.isOpen()) return;
                serial_.write((c + "\n").toLatin1());
                if (!quiet) workLog_->appendPlainText("> " + c);
            });
            return;
        }
        serial_.write((c + "\n").toLatin1());
        if (!quiet) workLog_->appendPlainText("> " + c);
    }

    void onReadyRead() {
        rxBuf_.append(serial_.readAll());
        int idx;
        while ((idx = rxBuf_.indexOf('\n')) >= 0) {
            QByteArray raw = rxBuf_.left(idx).trimmed();
            rxBuf_.remove(0, idx + 1);
            if (raw.isEmpty()) continue;
            QString qln = QString::fromLatin1(raw);
            std::string ln = qln.toStdString();
            bool isSensor = qln.startsWith("SENSOR ");
            if (!(isSensor && chkAutoPoll_->isChecked())) workLog_->appendPlainText("< " + qln);
            if (night::parseState(ln, st_) || night::parseSensor(ln, st_) || night::parseEvPhase(ln, st_)) {
                syncUi();
            } else if (night::parseSleepEnter(ln, st_)) {
                chkAutoPoll_->setChecked(false);
                syncUi();
            } else if (qln.startsWith("EV WAKE ")) {
                st_.sleeping = false; syncUi();
            } else if (qln.startsWith("REGS ")) {
                lblRegs_->setText(qln);
            }
        }
    }

    void syncUi() {
        lblOp_->setText(QString::fromStdString(st_.opMode + " (POL=" + st_.policy + ")"));
        lblRun_->setText(QString::fromStdString(st_.runState) + (st_.sleeping ? QString::fromUtf8(" [СПИТ]") : QString::fromUtf8(" [АКТИВЕН]")));
        lblPhase_->setText(QString::fromStdString(st_.phase));
        lblSlp_->setText(QString::fromStdString(st_.sleepType));
        lblNight_->setText(QString::fromUtf8("%1 (DARK=%2, RTCN=%3)")
            .arg(st_.isNight ? QString::fromUtf8("НОЧЬ") : QString::fromUtf8("ДЕНЬ"))
            .arg(st_.isDark ? 1 : 0).arg(st_.rtcNight ? 1 : 0));
        lblCyc_->setText(QString("%1/%2 (BASE %3 ms)").arg(st_.cycDone).arg(st_.cycTarget).arg(st_.baseMs));
        lblWdt_->setText(QString("WDT=%1  WAKES=%2  T=%3 ms").arg(st_.wdtCnt).arg(st_.wakesCnt).arg(st_.tMs));
        double v = st_.rawLdr * 5.0 / 1023.0;
        lblLdr_->setText(QString::fromUtf8("RAW ADC0: %1 (%2 В) | Пороги %3/%4 | %5")
            .arg(st_.rawLdr).arg(v, 0, 'f', 2).arg(st_.thDark).arg(st_.thLight)
            .arg(st_.isDark ? QString::fromUtf8("ТЕМНО") : QString::fromUtf8("СВЕТЛО")));
        lblRtc_->setText(QString::fromUtf8("RTC (%1): %2 %3 | Окно %4-%5 | %6")
            .arg(QString::fromStdString(st_.rtcStatus), QString::fromStdString(st_.rtcDate), QString::fromStdString(st_.rtcStr))
            .arg(st_.winStart).arg(st_.winEnd)
            .arg(st_.rtcNight ? QString::fromUtf8("НОЧЬ") : QString::fromUtf8("ДЕНЬ")));
        lamp_->setBits(st_.bits);
        ldrBar_->setData(st_.rawLdr, st_.thDark, st_.thLight);
        rbPwd_->setChecked(st_.sleepType == "PWRDOWN"); rbIdle_->setChecked(st_.sleepType == "IDLE");
        rbAnd_->setChecked(st_.policy == "AND"); rbOr_->setChecked(st_.policy == "OR");
        rbLdr_->setChecked(st_.policy == "LDR"); rbRtc_->setChecked(st_.policy == "RTC");
    }

    void scanTools() {
        QString pf = qEnvironmentVariable("ProgramFiles", "C:/Program Files");
        QString pf86 = qEnvironmentVariable("ProgramFiles(x86)", "C:/Program Files (x86)");
        QString local = qEnvironmentVariable("LOCALAPPDATA");
        QString cli = QStandardPaths::findExecutable("arduino-cli");
        for (const QString &c : {QString("C:/Tools/arduino-cli/arduino-cli.exe"), local + "/Programs/Arduino CLI/arduino-cli.exe", pf + "/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"})
            if (cli.isEmpty() && QFileInfo::exists(c)) cli = c;
        edCli_->setText(cli); lblCliSt_->setText(cli.isEmpty() ? "NO" : "OK");
        QString ide = QStandardPaths::findExecutable("arduino-ide");
        for (const QString &c : {pf + "/Arduino IDE/Arduino IDE.exe", local + "/Programs/Arduino IDE/Arduino IDE.exe", pf86 + "/Arduino/arduino.exe"})
            if (ide.isEmpty() && QFileInfo::exists(c)) ide = c;
        edIde_->setText(ide); lblIdeSt_->setText(ide.isEmpty() ? "NO" : "OK");
        QString dude = QStandardPaths::findExecutable("avrdude");
        for (const QString &c : {QString("C:/Tools/avrdude/avrdude.exe"), findAvrdudeInArduino15("MiniCore"), findAvrdudeInArduino15("arduino")})
            if (dude.isEmpty() && !c.isEmpty() && QFileInfo::exists(c)) dude = c;
        edDude_->setText(dude); edDudeConf_->setText(findAvrdudeConf(dude)); lblDudeSt_->setText(dude.isEmpty() ? "NO" : "OK");
    }

    void runProc(const QString &exe, const QStringList &args, bool releasePort, bool reconnect) {
        if (proc_ || !QFileInfo::exists(exe.trimmed())) return;
        if (releasePort) disconnectSerial();
        reconnectAfter_ = reconnect;
        proc_ = new QProcess(this);
        proc_->setProcessChannelMode(QProcess::MergedChannels);
        connect(proc_, &QProcess::readyReadStandardOutput, this, [this]{ flashLog_->appendPlainText(QString::fromUtf8(proc_->readAllStandardOutput()).trimmed()); });
        connect(proc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus){
            flashLog_->appendPlainText(QString("# exit code = %1").arg(code));
            proc_->deleteLater(); proc_ = nullptr;
            if (code == 0 && reconnectAfter_) { cbPort_->setCurrentText(cbFlashPort_->currentText()); connectSerial(); }
        });
        proc_->start(exe.trimmed(), args);
    }

    void stopFlash() { if (proc_) proc_->terminate(); }
    void saveLog(QPlainTextEdit *ed, const QString &name) {
        QString p = QFileDialog::getSaveFileName(this, "Save", name, "Log (*.log *.txt)");
        if (p.isEmpty()) return;
        QFile f(p);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) { QTextStream ts(&f); ts << ed->toPlainText(); }
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    MainWindow w;
    w.show();
    return app.exec();
}
