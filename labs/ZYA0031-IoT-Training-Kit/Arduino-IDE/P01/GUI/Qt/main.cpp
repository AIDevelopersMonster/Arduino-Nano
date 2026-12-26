#include "protocol.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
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
#include <QVBoxLayout>
#include <QWidget>

#include <deque>

static const char *kDefaultFqbn =
    "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200";

class LampWidget : public QWidget {
public:
    explicit LampWidget(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedSize(68, 166);
    }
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
        p.drawEllipse(12, 10, 44, 44);
        p.setBrush(y ? QColor(250, 204, 21) : QColor(64, 56, 16));
        p.drawEllipse(12, 60, 44, 44);
        p.setBrush(g ? QColor(34, 197, 94) : QColor(16, 56, 24));
        p.drawEllipse(12, 110, 44, 44);
    }
private:
    std::string bits_ = "000";
};

class ChartWidget : public QWidget {
public:
    struct Pt { qint64 t; std::string bits; };
    explicit ChartWidget(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(130); }
    void push(qint64 t, const std::string &bits) {
        if (!pts_.empty() && pts_.back().t > t) pts_.clear();
        pts_.push_back({t, bits});
        while (pts_.size() > 120) pts_.pop_front();
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(248, 250, 252));
        const char *labels[3] = {"R (D8)", "Y (D7)", "G (D4)"};
        const QColor cols[3] = {QColor(220, 38, 38), QColor(202, 138, 4), QColor(22, 163, 74)};
        const int lp = 56, rp = 10;
        const double pw = qMax(10, width() - lp - rp);
        const double lh = (height() - 22.0) / 3.0;
        for (int i = 0; i < 3; ++i) {
            double yLow = 6 + i * lh + lh - 5;
            p.setPen(cols[i]);
            p.drawText(6, static_cast<int>(yLow - lh / 2 + 4), labels[i]);
            p.setPen(QPen(QColor(203, 213, 225), 1, Qt::DotLine));
            p.drawLine(lp, static_cast<int>(yLow), width() - rp, static_cast<int>(yLow));
        }
        if (pts_.size() < 2) {
            p.setPen(QColor(100, 116, 139));
            p.drawText(lp + 20, height() / 2, QString::fromUtf8("Ожидание UART-событий EV / STATE..."));
            return;
        }
        qint64 t0 = pts_.front().t;
        qint64 t1 = qMax(t0 + 1, pts_.back().t);
        double span = static_cast<double>(t1 - t0);
        for (int lane = 0; lane < 3; ++lane) {
            double yLow = 6 + lane * lh + lh - 5;
            double yHi = 6 + lane * lh + 5;
            p.setPen(QPen(cols[lane], 2));
            for (size_t i = 1; i < pts_.size(); ++i) {
                int x0 = lp + static_cast<int>(((pts_[i - 1].t - t0) / span) * pw);
                int x1 = lp + static_cast<int>(((pts_[i].t - t0) / span) * pw);
                int y0 = static_cast<int>(pts_[i - 1].bits[lane] == '1' ? yHi : yLow);
                int y1 = static_cast<int>(pts_[i].bits[lane] == '1' ? yHi : yLow);
                p.drawLine(x0, y0, x1, y0);
                p.drawLine(x1, y0, x1, y1);
            }
        }
        p.setPen(QColor(71, 85, 105));
        p.drawText(lp, height() - 4, QString::number(t0) + QString::fromUtf8(" мс"));
        p.drawText(width() - 120, height() - 4, QString::number(t1) + QString::fromUtf8(" мс (UART)"));
    }
private:
    std::deque<Pt> pts_;
};

static QString findSketchDir(const QString &start) {
    QDir d(start);
    for (int i = 0; i < 5; ++i) {
        QString c1 = d.filePath("NANO_P01_TrafficUnified/NANO_P01_TrafficUnified.ino");
        if (QFileInfo::exists(c1)) return QFileInfo(c1).absolutePath();
        QString ctl = d.filePath("Traffic-Light/NANO_P01_TrafficUnified/NANO_P01_TrafficUnified.ino");
        if (QFileInfo::exists(ctl)) return QFileInfo(ctl).absolutePath();
        QString c2 = d.filePath("NANO_P01_TrafficUnified.ino");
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
    QStringList vers = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QString &v : vers) {
        for (const QString &rel : {QString("bin/avrdude.exe"), QString("avrdude.exe"), QString("bin/avrdude"), QString("avrdude")}) {
            QString cand = d.filePath(v + "/" + rel);
            if (QFileInfo::exists(cand)) return cand;
        }
    }
    return "";
}

static QString probeVersion(const QString &exe, const QStringList &args) {
    if (exe.isEmpty() || !QFileInfo::exists(exe)) return "";
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(exe, args);
    if (!p.waitForFinished(3500)) { p.kill(); return "(timeout)"; }
    QString out = QString::fromUtf8(p.readAll()).trimmed();
    QStringList lines = out.split('\n');
    return lines.isEmpty() ? "" : lines.first().trimmed().left(120);
}

class MainWindow : public QMainWindow {
public:
    MainWindow() {
        setWindowTitle(QString::fromUtf8("KONTAKTS | NANO-P01 TRAFFIC/2 (C++ Qt)"));
        resize(1080, 760);

        auto *central = new QWidget(this);
        auto *rootLay = new QVBoxLayout(central);
        rootLay->setContentsMargins(0, 0, 0, 0);

        auto *hdr = new QWidget();
        hdr->setStyleSheet("background:#102a43; color:white;");
        auto *hLay = new QVBoxLayout(hdr);
        auto *ht = new QLabel("KONTAKTS  |  NANO-P01 TRAFFIC/2");
        ht->setStyleSheet("font-size:17px; font-weight:bold; color:white;");
        auto *hs = new QLabel(QString::fromUtf8("ZYA0031 IoT Training Kit · ATmega328PB (16 МГц) · Timer1 + Timer2 + INT0 · C++/Qt"));
        hs->setStyleSheet("color:#bcccdc; font-size:11px;");
        hLay->addWidget(ht);
        hLay->addWidget(hs);
        rootLay->addWidget(hdr);

        auto *tabs = new QTabWidget();
        auto *wWork = new QWidget();
        auto *wFlash = new QWidget();
        tabs->addTab(wWork, QString::fromUtf8("  Работа (TRAFFIC/2)  "));
        tabs->addTab(wFlash, QString::fromUtf8("  Прошивка и инструменты  "));
        rootLay->addWidget(tabs, 1);

        buildWorkTab(wWork);
        buildFlashTab(wFlash);
        setCentralWidget(central);

        refreshPorts();
        updatePreview();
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
    bool reconnectAfter_ = false;
    traffic::DeviceState state_;

    QComboBox *cbPort_, *cbFlashPort_;
    QLineEdit *edBaud_, *edBase_, *edG_, *edY_, *edR_, *edRY_, *edBlPairs_, *edBlMs_, *edStall_, *edRaw_;
    QLineEdit *edCli_, *edIde_, *edDude_, *edDudeConf_, *edSketch_, *edHex_, *edFqbn_;
    QRadioButton *rbTick_, *rbDirect_;
    QCheckBox *chkBlink_, *chkTrace_, *chkReconnect_;
    QPushButton *btnConn_;
    QLabel *lblStatus_, *lblMode_, *lblEng_, *lblPhase_, *lblCnt_, *lblOcr_, *lblT_, *lblStats_, *lblRegs_, *lblPrev_;
    QLabel *lblCliSt_, *lblIdeSt_, *lblDudeSt_;
    LampWidget *lamp_;
    ChartWidget *chart_;
    QPlainTextEdit *workLog_, *flashLog_;

    void buildWorkTab(QWidget *w) {
        auto *top = new QVBoxLayout(w);
        auto *gbConn = new QGroupBox(QString::fromUtf8("Подключение UART"));
        auto *cLay = new QHBoxLayout(gbConn);
        cbPort_ = new QComboBox(); cbPort_->setEditable(true); cbPort_->setMinimumWidth(100);
        auto *bRef = new QPushButton(QString::fromUtf8("Обновить"));
        edBaud_ = new QLineEdit("115200"); edBaud_->setFixedWidth(72);
        btnConn_ = new QPushButton(QString::fromUtf8("Подключить"));
        auto *bDtr = new QPushButton(QString::fromUtf8("Сброс DTR"));
        lblStatus_ = new QLabel(QString::fromUtf8("Отключено"));
        cLay->addWidget(new QLabel(QString::fromUtf8("Порт:")));
        cLay->addWidget(cbPort_);
        cLay->addWidget(bRef);
        cLay->addWidget(new QLabel("Baud:"));
        cLay->addWidget(edBaud_);
        cLay->addWidget(btnConn_);
        cLay->addWidget(bDtr);
        cLay->addStretch();
        cLay->addWidget(lblStatus_);
        top->addWidget(gbConn);

        connect(bRef, &QPushButton::clicked, this, [this]{ refreshPorts(); });
        connect(btnConn_, &QPushButton::clicked, this, [this]{ if (serial_.isOpen()) disconnectSerial(); else connectSerial(); });
        connect(bDtr, &QPushButton::clicked, this, [this]{
            if (!serial_.isOpen()) return;
            serial_.setDataTerminalReady(false);
            QThread::msleep(120);
            serial_.setDataTerminalReady(true);
            workLog_->appendPlainText(QString::fromUtf8("# Импульс DTR отправлен"));
        });
        connect(&serial_, &QSerialPort::readyRead, this, [this]{ onReadyRead(); });

        auto *body = new QHBoxLayout();
        auto *left = new QVBoxLayout();
        auto *right = new QVBoxLayout();

        auto *gbLamp = new QGroupBox(QString::fromUtf8("Состояние устройства (из UART)"));
        auto *lGrid = new QGridLayout(gbLamp);
        lamp_ = new LampWidget();
        lGrid->addWidget(lamp_, 0, 0, 7, 1);
        lblMode_ = new QLabel("-"); lblEng_ = new QLabel("-"); lblPhase_ = new QLabel("-");
        lblCnt_ = new QLabel("-"); lblOcr_ = new QLabel("-"); lblT_ = new QLabel("-");
        lblStats_ = new QLabel("RAW=0 IGN=0 ACC=0 DROP=0");
        lGrid->addWidget(new QLabel(QString::fromUtf8("Режим:")), 0, 1); lGrid->addWidget(lblMode_, 0, 2);
        lGrid->addWidget(new QLabel(QString::fromUtf8("Движок:")), 1, 1); lGrid->addWidget(lblEng_, 1, 2);
        lGrid->addWidget(new QLabel(QString::fromUtf8("Фаза:")), 2, 1); lGrid->addWidget(lblPhase_, 2, 2);
        lGrid->addWidget(new QLabel(QString::fromUtf8("Счёт/Шаг:")), 3, 1); lGrid->addWidget(lblCnt_, 3, 2);
        lGrid->addWidget(new QLabel("OCR1A:"), 4, 1); lGrid->addWidget(lblOcr_, 4, 2);
        lGrid->addWidget(new QLabel("T (Timer2):"), 5, 1); lGrid->addWidget(lblT_, 5, 2);
        lGrid->addWidget(lblStats_, 6, 1, 1, 2);
        left->addWidget(gbLamp);

        auto *gbEng = new QGroupBox(QString::fromUtf8("Таймер 1: движок и соотношение (G:Y:R:RY)"));
        auto *eLay = new QVBoxLayout(gbEng);
        auto *er0 = new QHBoxLayout();
        rbTick_ = new QRadioButton(QString::fromUtf8("TICK (/256 + счётчик)")); rbTick_->setChecked(true);
        rbDirect_ = new QRadioButton(QString::fromUtf8("DIRECT (/1024 OCR1A)"));
        er0->addWidget(rbTick_); er0->addWidget(rbDirect_);
        eLay->addLayout(er0);
        auto *er1 = new QHBoxLayout();
        edBase_ = new QLineEdit("1000"); edBase_->setFixedWidth(52);
        edG_ = new QLineEdit("4"); edG_->setFixedWidth(34);
        edY_ = new QLineEdit("2"); edY_->setFixedWidth(34);
        edR_ = new QLineEdit("2"); edR_->setFixedWidth(34);
        edRY_ = new QLineEdit("1"); edRY_->setFixedWidth(34);
        er1->addWidget(new QLabel("BASE:")); er1->addWidget(edBase_);
        er1->addWidget(new QLabel("G:")); er1->addWidget(edG_);
        er1->addWidget(new QLabel("Y:")); er1->addWidget(edY_);
        er1->addWidget(new QLabel("R:")); er1->addWidget(edR_);
        er1->addWidget(new QLabel("RY:")); er1->addWidget(edRY_);
        eLay->addLayout(er1);
        lblPrev_ = new QLabel(); lblPrev_->setWordWrap(true);
        eLay->addWidget(lblPrev_);
        auto *er2 = new QHBoxLayout();
        auto *bApply = new QPushButton(QString::fromUtf8("Применить"));
        auto *bP1 = new QPushButton("4:2:2:1");
        auto *bP2 = new QPushButton("2:1:4:1");
        er2->addWidget(bApply); er2->addWidget(bP1); er2->addWidget(bP2);
        eLay->addLayout(er2);
        left->addWidget(gbEng);

        auto prevFn = [this]{ updatePreview(); };
        connect(rbTick_, &QRadioButton::toggled, this, prevFn);
        connect(edBase_, &QLineEdit::textChanged, this, prevFn);
        connect(edG_, &QLineEdit::textChanged, this, prevFn);
        connect(edY_, &QLineEdit::textChanged, this, prevFn);
        connect(edR_, &QLineEdit::textChanged, this, prevFn);
        connect(edRY_, &QLineEdit::textChanged, this, prevFn);
        connect(bP1, &QPushButton::clicked, this, [this]{ edG_->setText("4"); edY_->setText("2"); edR_->setText("2"); edRY_->setText("1"); });
        connect(bP2, &QPushButton::clicked, this, [this]{ edG_->setText("2"); edY_->setText("1"); edR_->setText("4"); edRY_->setText("1"); });
        connect(bApply, &QPushButton::clicked, this, [this]{
            std::string eng = rbTick_->isChecked() ? "TICK" : "DIRECT";
            std::string msg;
            int b = edBase_->text().toInt(), g = edG_->text().toInt(), y = edY_->text().toInt(), r = edR_->text().toInt(), ry = edRY_->text().toInt();
            if (!traffic::calcPreview(eng, b, g, y, r, ry, msg)) {
                QMessageBox::warning(this, "TRAFFIC/2", QString::fromStdString(msg));
                return;
            }
            sendCmd(QString("ENGINE %1").arg(QString::fromStdString(eng)));
            sendCmd(QString("BASE %1").arg(b));
            sendCmd(QString("RATIO %1 %2 %3 %4").arg(g).arg(y).arg(r).arg(ry));
        });

        auto *gbBl = new QGroupBox(QString::fromUtf8("ГОСТ-мигание зелёного (GREEN_BLINK)"));
        auto *blLay = new QHBoxLayout(gbBl);
        chkBlink_ = new QCheckBox(QString::fromUtf8("Вкл")); chkBlink_->setChecked(true);
        edBlPairs_ = new QLineEdit("3"); edBlPairs_->setFixedWidth(36);
        edBlMs_ = new QLineEdit("400"); edBlMs_->setFixedWidth(48);
        auto *bBl = new QPushButton(QString::fromUtf8("Применить"));
        blLay->addWidget(chkBlink_);
        blLay->addWidget(new QLabel(QString::fromUtf8("Пар:"))); blLay->addWidget(edBlPairs_);
        blLay->addWidget(new QLabel(QString::fromUtf8("мс:"))); blLay->addWidget(edBlMs_);
        blLay->addWidget(bBl);
        connect(bBl, &QPushButton::clicked, this, [this]{
            sendCmd(QString("BLINK %1 %2 %3").arg(chkBlink_->isChecked() ? 1 : 0).arg(edBlPairs_->text().trimmed()).arg(edBlMs_->text().trimmed()));
        });
        left->addWidget(gbBl);

        auto *gbMode = new QGroupBox(QString::fromUtf8("Режимы, кнопка и автономность"));
        auto *mLay = new QVBoxLayout(gbMode);
        auto *mr1 = new QHBoxLayout();
        for (const QString &m : {"AUTO", "MANUAL", "NIGHT", "FAULT"}) {
            auto *bm = new QPushButton(m);
            connect(bm, &QPushButton::clicked, this, [this, m]{ sendCmd("MODE " + m); });
            mr1->addWidget(bm);
        }
        mLay->addLayout(mr1);
        auto *mr2 = new QHBoxLayout();
        for (const QString &c : {"NEXT", "BTN", "RESETCNT", "GET", "REGS"}) {
            auto *bc = new QPushButton(c);
            connect(bc, &QPushButton::clicked, this, [this, c]{ sendCmd(c); });
            mr2->addWidget(bc);
        }
        mLay->addLayout(mr2);
        auto *mr3 = new QHBoxLayout();
        auto *bIrq = new QPushButton("IRQ");
        auto *bPoll = new QPushButton("POLL");
        chkTrace_ = new QCheckBox("TRACE");
        edStall_ = new QLineEdit("3000"); edStall_->setFixedWidth(50);
        auto *bStall = new QPushButton(QString::fromUtf8("STALL мс"));
        connect(bIrq, &QPushButton::clicked, this, [this]{ sendCmd("INPUT IRQ"); });
        connect(bPoll, &QPushButton::clicked, this, [this]{ sendCmd("INPUT POLL"); });
        connect(chkTrace_, &QCheckBox::toggled, this, [this](bool on){ if (serial_.isOpen()) sendCmd(on ? "TRACE 1" : "TRACE 0"); });
        connect(bStall, &QPushButton::clicked, this, [this]{ sendCmd("STALL " + edStall_->text().trimmed()); });
        mr3->addWidget(bIrq); mr3->addWidget(bPoll); mr3->addWidget(chkTrace_); mr3->addWidget(edStall_); mr3->addWidget(bStall);
        mLay->addLayout(mr3);
        left->addWidget(gbMode);
        left->addStretch();

        auto *gbChart = new QGroupBox(QString::fromUtf8("Временная диаграмма UART-событий (не измерение Saleae!)"));
        auto *chLay = new QVBoxLayout(gbChart);
        chart_ = new ChartWidget();
        chLay->addWidget(chart_);
        right->addWidget(gbChart);

        auto *gbLog = new QGroupBox(QString::fromUtf8("Журнал UART0 (TRAFFIC/2)"));
        auto *lgLay = new QVBoxLayout(gbLog);
        lblRegs_ = new QLabel(QString::fromUtf8("REGS: (нет данных)"));
        lblRegs_->setWordWrap(true);
        workLog_ = new QPlainTextEdit(); workLog_->setReadOnly(true);
        workLog_->setStyleSheet("background:#0f172a; color:#e2e8f0; font-family:Consolas,monospace;");
        auto *rr = new QHBoxLayout();
        edRaw_ = new QLineEdit();
        auto *bSend = new QPushButton(QString::fromUtf8("Отправить"));
        auto *bSave = new QPushButton(QString::fromUtf8("Сохранить"));
        auto *bClr = new QPushButton(QString::fromUtf8("Очистить"));
        connect(edRaw_, &QLineEdit::returnPressed, this, [this]{ if (!edRaw_->text().trimmed().isEmpty()) { sendCmd(edRaw_->text().trimmed()); edRaw_->clear(); } });
        connect(bSend, &QPushButton::clicked, this, [this]{ if (!edRaw_->text().trimmed().isEmpty()) { sendCmd(edRaw_->text().trimmed()); edRaw_->clear(); } });
        connect(bSave, &QPushButton::clicked, this, [this]{ saveLog(workLog_, "p01_uart.log"); });
        connect(bClr, &QPushButton::clicked, workLog_, &QPlainTextEdit::clear);
        rr->addWidget(new QLabel(QString::fromUtf8("Команда:"))); rr->addWidget(edRaw_, 1); rr->addWidget(bSend); rr->addWidget(bSave); rr->addWidget(bClr);
        lgLay->addWidget(lblRegs_); lgLay->addWidget(workLog_, 1); lgLay->addLayout(rr);
        right->addWidget(gbLog, 1);

        body->addLayout(left);
        body->addLayout(right, 1);
        top->addLayout(body, 1);
    }

    void buildFlashTab(QWidget *w) {
        auto *top = new QVBoxLayout(w);

        auto *gbTools = new QGroupBox(QString::fromUtf8("Обнаруженные инструменты (arduino-cli / Arduino IDE / avrdude)"));
        auto *tg = new QGridLayout(gbTools);
        lblCliSt_ = new QLabel("..."); lblIdeSt_ = new QLabel("..."); lblDudeSt_ = new QLabel("...");
        edCli_ = new QLineEdit(); edIde_ = new QLineEdit(); edDude_ = new QLineEdit(); edDudeConf_ = new QLineEdit();
        auto *bc1 = new QPushButton(QString::fromUtf8("Обзор..."));
        auto *bc2 = new QPushButton(QString::fromUtf8("Обзор..."));
        auto *bc3 = new QPushButton(QString::fromUtf8("Обзор..."));
        auto *bRe = new QPushButton(QString::fromUtf8("Пересканировать"));
        tg->addWidget(new QLabel("arduino-cli:"), 0, 0); tg->addWidget(lblCliSt_, 0, 1); tg->addWidget(edCli_, 0, 2); tg->addWidget(bc1, 0, 3);
        tg->addWidget(new QLabel("Arduino IDE:"), 1, 0); tg->addWidget(lblIdeSt_, 1, 1); tg->addWidget(edIde_, 1, 2); tg->addWidget(bc2, 1, 3);
        tg->addWidget(new QLabel("avrdude:"), 2, 0); tg->addWidget(lblDudeSt_, 2, 1); tg->addWidget(edDude_, 2, 2); tg->addWidget(bc3, 2, 3);
        tg->addWidget(new QLabel("avrdude.conf:"), 3, 0); tg->addWidget(edDudeConf_, 3, 2); tg->addWidget(bRe, 3, 3);
        tg->setColumnStretch(2, 1);
        connect(bc1, &QPushButton::clicked, this, [this]{ QString p = QFileDialog::getOpenFileName(this, "arduino-cli"); if (!p.isEmpty()) { edCli_->setText(p); lblCliSt_->setText(QString::fromUtf8("ВЫБРАН")); } });
        connect(bc2, &QPushButton::clicked, this, [this]{ QString p = QFileDialog::getOpenFileName(this, "Arduino IDE"); if (!p.isEmpty()) { edIde_->setText(p); lblIdeSt_->setText(QString::fromUtf8("ВЫБРАНА")); } });
        connect(bc3, &QPushButton::clicked, this, [this]{ QString p = QFileDialog::getOpenFileName(this, "avrdude"); if (!p.isEmpty()) { edDude_->setText(p); edDudeConf_->setText(findAvrdudeConf(p)); lblDudeSt_->setText(QString::fromUtf8("ВЫБРАН")); } });
        connect(bRe, &QPushButton::clicked, this, [this]{ scanTools(); });
        top->addWidget(gbTools);

        auto *gbCfg = new QGroupBox(QString::fromUtf8("Проект, профиль и порт"));
        auto *cg = new QGridLayout(gbCfg);
        edSketch_ = new QLineEdit(findSketchDir(QCoreApplication::applicationDirPath()));
        if (edSketch_->text().isEmpty()) edSketch_->setText(findSketchDir(QDir::currentPath()));
        edHex_ = new QLineEdit();
        edFqbn_ = new QLineEdit(kDefaultFqbn);
        auto *bsk = new QPushButton(QString::fromUtf8("Обзор..."));
        auto *bhx = new QPushButton(QString::fromUtf8("Обзор..."));
        cbFlashPort_ = new QComboBox(); cbFlashPort_->setEditable(true); cbFlashPort_->setMinimumWidth(100);
        auto *bRef2 = new QPushButton(QString::fromUtf8("Обновить порты"));
        chkReconnect_ = new QCheckBox(QString::fromUtf8("Автоподключать вкладку «Работа» после успешной загрузки")); chkReconnect_->setChecked(true);
        cg->addWidget(new QLabel(QString::fromUtf8("Папка скетча:")), 0, 0); cg->addWidget(edSketch_, 0, 1); cg->addWidget(bsk, 0, 2);
        cg->addWidget(new QLabel(QString::fromUtf8("Файл .hex:")), 1, 0); cg->addWidget(edHex_, 1, 1); cg->addWidget(bhx, 1, 2);
        cg->addWidget(new QLabel("FQBN:"), 2, 0); cg->addWidget(edFqbn_, 2, 1, 1, 2);
        auto *pr = new QHBoxLayout();
        pr->addWidget(new QLabel("COM:")); pr->addWidget(cbFlashPort_); pr->addWidget(bRef2); pr->addSpacing(12); pr->addWidget(chkReconnect_); pr->addStretch();
        cg->addLayout(pr, 3, 0, 1, 3);
        cg->setColumnStretch(1, 1);
        connect(bsk, &QPushButton::clicked, this, [this]{ QString p = QFileDialog::getExistingDirectory(this, QString::fromUtf8("Папка скетча")); if (!p.isEmpty()) edSketch_->setText(p); });
        connect(bhx, &QPushButton::clicked, this, [this]{ QString p = QFileDialog::getOpenFileName(this, "HEX", "", "Intel HEX (*.hex)"); if (!p.isEmpty()) edHex_->setText(p); });
        connect(bRef2, &QPushButton::clicked, this, [this]{ refreshPorts(); });
        top->addWidget(gbCfg);

        auto *gbAct = new QGroupBox(QString::fromUtf8("Действия"));
        auto *al = new QVBoxLayout(gbAct);
        auto *r1 = new QHBoxLayout();
        r1->addWidget(new QLabel("arduino-cli:"));
        auto *bCore = new QPushButton(QString::fromUtf8("Проверить MiniCore"));
        auto *bComp = new QPushButton(QString::fromUtf8("Собрать (Compile)"));
        auto *bCU = new QPushButton(QString::fromUtf8("Собрать и прошить"));
        auto *bUp = new QPushButton(QString::fromUtf8("Только прошить"));
        r1->addWidget(bCore); r1->addWidget(bComp); r1->addWidget(bCU); r1->addWidget(bUp); r1->addStretch();
        al->addLayout(r1);
        auto *r2 = new QHBoxLayout();
        r2->addWidget(new QLabel("Arduino IDE:"));
        auto *bIde = new QPushButton(QString::fromUtf8("Открыть скетч в Arduino IDE"));
        r2->addWidget(bIde); r2->addStretch();
        al->addLayout(r2);
        auto *r3 = new QHBoxLayout();
        r3->addWidget(new QLabel("avrdude:"));
        auto *bUr = new QPushButton(QString::fromUtf8("Тест UART (Urclock -n)"));
        auto *bUs = new QPushButton(QString::fromUtf8("Тест USBasp (-n)"));
        auto *bHx = new QPushButton(QString::fromUtf8("Прошить .hex (Urclock)"));
        auto *bStop = new QPushButton(QString::fromUtf8("Стоп"));
        r3->addWidget(bUr); r3->addWidget(bUs); r3->addWidget(bHx); r3->addStretch(); r3->addWidget(bStop);
        al->addLayout(r3);
        top->addWidget(gbAct);

        connect(bCore, &QPushButton::clicked, this, [this]{ runProc(edCli_->text(), {"core", "list"}, false, false); });
        connect(bComp, &QPushButton::clicked, this, [this]{ runProc(edCli_->text(), {"compile", "--fqbn", edFqbn_->text().trimmed(), edSketch_->text().trimmed()}, false, false); });
        connect(bCU, &QPushButton::clicked, this, [this]{
            QString port = QString::fromStdString(traffic::normalizePort(cbFlashPort_->currentText().toStdString()));
            cbFlashPort_->setCurrentText(port);
            runProc(edCli_->text(), {"compile", "-u", "-p", port, "--fqbn", edFqbn_->text().trimmed(), edSketch_->text().trimmed()}, true, chkReconnect_->isChecked());
        });
        connect(bUp, &QPushButton::clicked, this, [this]{
            QString port = QString::fromStdString(traffic::normalizePort(cbFlashPort_->currentText().toStdString()));
            cbFlashPort_->setCurrentText(port);
            runProc(edCli_->text(), {"upload", "-p", port, "--fqbn", edFqbn_->text().trimmed(), edSketch_->text().trimmed(), "--verbose"}, true, chkReconnect_->isChecked());
        });
        connect(bIde, &QPushButton::clicked, this, [this]{
            QString ide = edIde_->text().trimmed();
            if (!QFileInfo::exists(ide)) { QMessageBox::warning(this, "Arduino IDE", QString::fromUtf8("IDE не найдена.")); return; }
            QString sk = edSketch_->text().trimmed();
            QString ino = QDir(sk).filePath(QFileInfo(sk).fileName() + ".ino");
            QString target = QFileInfo::exists(ino) ? ino : sk;
            QProcess::startDetached(ide, target.isEmpty() ? QStringList{} : QStringList{target});
            flashLog_->appendPlainText(QString::fromUtf8("# Запущена Arduino IDE: ") + target);
        });
        connect(bUr, &QPushButton::clicked, this, [this]{
            QString port = QString::fromStdString(traffic::normalizePort(cbFlashPort_->currentText().toStdString()));
            QStringList a = dudePrefix();
            a << "-c" << "urclock" << "-p" << "m328pb" << "-P" << port << "-b" << "115200" << "-n" << "-v";
            runProc(edDude_->text(), a, true, false);
        });
        connect(bUs, &QPushButton::clicked, this, [this]{
            QStringList a = dudePrefix();
            a << "-c" << "usbasp-clone" << "-p" << "m328pb" << "-P" << "usb" << "-n" << "-v";
            runProc(edDude_->text(), a, false, false);
        });
        connect(bHx, &QPushButton::clicked, this, [this]{
            QString hx = edHex_->text().trimmed();
            if (!QFileInfo::exists(hx)) { QMessageBox::warning(this, "HEX", QString::fromUtf8("Выберите существующий .hex.")); return; }
            QString port = QString::fromStdString(traffic::normalizePort(cbFlashPort_->currentText().toStdString()));
            if (QMessageBox::question(this, QString::fromUtf8("Подтверждение"), QString::fromUtf8("Записать ") + hx + " via " + port + "?") != QMessageBox::Yes) return;
            QStringList a = dudePrefix();
            a << "-c" << "urclock" << "-p" << "m328pb" << "-P" << port << "-b" << "115200" << "-D" << "-xnometadata" << "-U" << ("flash:w:" + hx + ":i");
            runProc(edDude_->text(), a, true, chkReconnect_->isChecked());
        });
        connect(bStop, &QPushButton::clicked, this, [this]{ stopFlash(); });

        auto *gbOut = new QGroupBox(QString::fromUtf8("Консоль инструментов"));
        auto *ol = new QVBoxLayout(gbOut);
        flashLog_ = new QPlainTextEdit(); flashLog_->setReadOnly(true);
        flashLog_->setStyleSheet("background:#0f172a; color:#e2e8f0; font-family:Consolas,monospace;");
        auto *fb = new QHBoxLayout();
        auto *bfSave = new QPushButton(QString::fromUtf8("Сохранить лог"));
        auto *bfClr = new QPushButton(QString::fromUtf8("Очистить"));
        connect(bfSave, &QPushButton::clicked, this, [this]{ saveLog(flashLog_, "p01_flash.log"); });
        connect(bfClr, &QPushButton::clicked, flashLog_, &QPlainTextEdit::clear);
        fb->addStretch(); fb->addWidget(bfSave); fb->addWidget(bfClr);
        ol->addWidget(flashLog_, 1); ol->addLayout(fb);
        top->addWidget(gbOut, 1);
    }

    QStringList dudePrefix() const {
        QStringList a;
        QString conf = edDudeConf_->text().trimmed();
        if (!conf.isEmpty() && QFileInfo::exists(conf)) a << "-C" << conf;
        return a;
    }

    void refreshPorts() {
        QString cur1 = cbPort_->currentText(), cur2 = cbFlashPort_->currentText();
        cbPort_->clear(); cbFlashPort_->clear();
        for (const auto &info : QSerialPortInfo::availablePorts()) {
            cbPort_->addItem(info.portName());
            cbFlashPort_->addItem(info.portName());
        }
        if (!cur1.isEmpty()) cbPort_->setCurrentText(cur1);
        else if (cbPort_->count() > 0) cbPort_->setCurrentIndex(0);
        if (!cur2.isEmpty()) cbFlashPort_->setCurrentText(cur2);
        else if (cbFlashPort_->count() > 0) cbFlashPort_->setCurrentIndex(0);
    }

    void updatePreview() {
        std::string msg;
        bool ok = traffic::calcPreview(
            rbTick_->isChecked() ? "TICK" : "DIRECT",
            edBase_->text().toInt(), edG_->text().toInt(), edY_->text().toInt(),
            edR_->text().toInt(), edRY_->text().toInt(), msg);
        lblPrev_->setText((ok ? "OK: " : "ERR: ") + QString::fromStdString(msg));
    }

    void connectSerial() {
        QString port = QString::fromStdString(traffic::normalizePort(cbPort_->currentText().toStdString()));
        cbPort_->setCurrentText(port); cbFlashPort_->setCurrentText(port);
        serial_.setPortName(port);
        serial_.setBaudRate(edBaud_->text().toInt());
        serial_.setDataBits(QSerialPort::Data8);
        serial_.setParity(QSerialPort::NoParity);
        serial_.setStopBits(QSerialPort::OneStop);
        serial_.setFlowControl(QSerialPort::NoFlowControl);
        if (!serial_.open(QIODevice::ReadWrite)) {
            QMessageBox::critical(this, "UART", serial_.errorString());
            return;
        }
        serial_.setDataTerminalReady(true);
        serial_.setRequestToSend(true);
        btnConn_->setText(QString::fromUtf8("Отключить"));
        lblStatus_->setText(QString::fromUtf8("Подключено: ") + port);
        workLog_->appendPlainText(QString::fromUtf8("# Подключено к ") + port);
    }

    void disconnectSerial() {
        if (serial_.isOpen()) {
            serial_.close();
            btnConn_->setText(QString::fromUtf8("Подключить"));
            lblStatus_->setText(QString::fromUtf8("Отключено"));
            workLog_->appendPlainText(QString::fromUtf8("# Отключено"));
        }
    }

    void sendCmd(const QString &cmd) {
        if (!serial_.isOpen()) { QMessageBox::information(this, "UART", QString::fromUtf8("Сначала подключитесь.")); return; }
        QByteArray d = (cmd.trimmed() + "\n").toLatin1();
        serial_.write(d);
        workLog_->appendPlainText("> " + cmd.trimmed());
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
            workLog_->appendPlainText("< " + qln);
            if (traffic::parseState(ln, state_) || traffic::parseEv(ln, state_)) {
                chart_->push(state_.tMs, state_.bits);
                syncUi();
            } else if (traffic::parseBounce(ln, state_)) {
                syncUi();
            } else if (qln.startsWith("REGS ")) {
                lblRegs_->setText(qln);
            }
        }
    }

    void syncUi() {
        lblMode_->setText(QString::fromStdString(state_.mode + " (" + state_.inputMode + ")"));
        lblEng_->setText(QString::fromStdString(state_.engine) + QString(" (BASE %1 ms)").arg(state_.baseMs));
        lblPhase_->setText(QString::fromStdString(state_.phase));
        lblCnt_->setText(QString("%1/%2").arg(state_.cntCur).arg(state_.cntTgt));
        lblOcr_->setText(QString("%1 (0x%2)").arg(state_.ocr1a).arg(state_.ocr1a, 4, 16, QChar('0')).toUpper());
        lblT_->setText(QString("%1 ms").arg(state_.tMs));
        lblStats_->setText(QString("RAW=%1 IGN=%2 ACC=%3 DROP=%4").arg(state_.raw).arg(state_.ign).arg(state_.acc).arg(state_.drop));
        lamp_->setBits(state_.bits);
    }

    void scanTools() {
        flashLog_->appendPlainText(QString::fromUtf8("# Поиск arduino-cli, Arduino IDE и avrdude..."));
        QString pf = qEnvironmentVariable("ProgramFiles", "C:/Program Files");
        QString pf86 = qEnvironmentVariable("ProgramFiles(x86)", "C:/Program Files (x86)");
        QString local = qEnvironmentVariable("LOCALAPPDATA");

        QString cli = QStandardPaths::findExecutable("arduino-cli");
        for (const QString &c : {
            QString("C:/Tools/arduino-cli/arduino-cli.exe"),
            local + "/Programs/Arduino CLI/arduino-cli.exe",
            pf + "/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe",
            local + "/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
        }) { if (cli.isEmpty() && QFileInfo::exists(c)) cli = c; }
        if (!cli.isEmpty()) {
            edCli_->setText(cli); lblCliSt_->setText(QString::fromUtf8("НАЙДЕН")); lblCliSt_->setStyleSheet("color:#1b7f37;font-weight:bold;");
            flashLog_->appendPlainText("[OK] arduino-cli: " + cli + " | " + probeVersion(cli, {"version"}));
        } else {
            lblCliSt_->setText(QString::fromUtf8("НЕ НАЙДЕН")); lblCliSt_->setStyleSheet("color:#b42318;font-weight:bold;");
            flashLog_->appendPlainText(QString::fromUtf8("[--] arduino-cli не обнаружен"));
        }

        QString ide = QStandardPaths::findExecutable("arduino-ide");
        for (const QString &c : {
            pf + "/Arduino IDE/Arduino IDE.exe",
            local + "/Programs/Arduino IDE/Arduino IDE.exe",
            pf86 + "/Arduino/arduino.exe",
            QString("/Applications/Arduino IDE.app")
        }) { if (ide.isEmpty() && QFileInfo::exists(c)) ide = c; }
        if (!ide.isEmpty()) {
            edIde_->setText(ide); lblIdeSt_->setText(QString::fromUtf8("НАЙДЕНА")); lblIdeSt_->setStyleSheet("color:#1b7f37;font-weight:bold;");
            flashLog_->appendPlainText("[OK] Arduino IDE: " + ide);
        } else {
            lblIdeSt_->setText(QString::fromUtf8("НЕ НАЙДЕНА")); lblIdeSt_->setStyleSheet("color:#b42318;font-weight:bold;");
            flashLog_->appendPlainText(QString::fromUtf8("[--] Arduino IDE не обнаружена"));
        }

        QString dude = QStandardPaths::findExecutable("avrdude");
        for (const QString &c : {
            QString("C:/Tools/avrdude/avrdude.exe"),
            QString("C:/avrdude/avrdude.exe"),
            pf + "/avrdude/avrdude.exe",
            pf + "/AVRDUDESS/avrdude.exe",
            pf86 + "/AVRDUDESS/avrdude.exe",
            findAvrdudeInArduino15("MiniCore"),
            findAvrdudeInArduino15("arduino")
        }) { if (dude.isEmpty() && !c.isEmpty() && QFileInfo::exists(c)) dude = c; }
        if (!dude.isEmpty()) {
            edDude_->setText(dude); edDudeConf_->setText(findAvrdudeConf(dude));
            lblDudeSt_->setText(QString::fromUtf8("НАЙДЕН")); lblDudeSt_->setStyleSheet("color:#1b7f37;font-weight:bold;");
            flashLog_->appendPlainText("[OK] avrdude: " + dude + " | " + probeVersion(dude, {"--version"}));
        } else {
            lblDudeSt_->setText(QString::fromUtf8("НЕ НАЙДЕН")); lblDudeSt_->setStyleSheet("color:#b42318;font-weight:bold;");
            flashLog_->appendPlainText(QString::fromUtf8("[--] avrdude не обнаружен"));
        }
    }

    void runProc(const QString &exe, const QStringList &args, bool releasePort, bool reconnect) {
        if (proc_) { QMessageBox::information(this, "Busy", QString::fromUtf8("Дождитесь завершения процесса.")); return; }
        if (exe.trimmed().isEmpty() || !QFileInfo::exists(exe.trimmed())) { QMessageBox::warning(this, "Tool", QString::fromUtf8("Файл инструмента не найден.")); return; }
        if (releasePort) disconnectSerial();
        reconnectAfter_ = reconnect;

        proc_ = new QProcess(this);
        proc_->setProcessChannelMode(QProcess::MergedChannels);
        connect(proc_, &QProcess::readyReadStandardOutput, this, [this]{
            flashLog_->appendPlainText(QString::fromUtf8(proc_->readAllStandardOutput()).trimmed());
        });
        connect(proc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus){
            flashLog_->appendPlainText(QString("# exit code = %1").arg(code));
            proc_->deleteLater();
            proc_ = nullptr;
            if (code == 0 && reconnectAfter_) {
                cbPort_->setCurrentText(cbFlashPort_->currentText());
                connectSerial();
            }
        });
        flashLog_->appendPlainText("\n>> " + exe + " " + args.join(' '));
        proc_->start(exe.trimmed(), args);
    }

    void stopFlash() {
        if (proc_) { proc_->terminate(); }
    }

    void saveLog(QPlainTextEdit *ed, const QString &name) {
        QString p = QFileDialog::getSaveFileName(this, "Save", name, "Log (*.log *.txt)");
        if (p.isEmpty()) return;
        QFile f(p);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream ts(&f);
            ts << ed->toPlainText();
        }
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    MainWindow w;
    w.show();
    return app.exec();
}
