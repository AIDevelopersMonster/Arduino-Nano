#include "protocol.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <deque>

struct PlotSample { double tempC, spC, out1, out2; };

class LampWidget : public QWidget {
public:
    explicit LampWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedSize(58, 138); }
    void setState(bool rOn, const QColor &yCol, bool gOn) { r_ = rOn; y_ = yCol; g_ = gOn; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(rect(), QColor(31, 41, 51));
        p.setPen(QPen(QColor(100, 116, 139), 1.5));
        p.setBrush(r_ ? QColor(239, 68, 68) : QColor(64, 16, 16)); p.drawEllipse(10, 6, 38, 38);
        p.setBrush(y_);                                            p.drawEllipse(10, 50, 38, 38);
        p.setBrush(g_ ? QColor(34, 197, 94) : QColor(16, 56, 24)); p.drawEllipse(10, 94, 38, 38);
    }
private:
    bool r_ = false, g_ = false;
    QColor y_ = QColor(64, 56, 16);
};

class PlotWidget : public QWidget {
public:
    explicit PlotWidget(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(250); }
    void addSample(const PlotSample &s) {
        if (pts_.size() >= 240) pts_.pop_front();
        pts_.push_back(s);
        update();
    }
    void clear() { pts_.clear(); update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(rect(), QColor(15, 23, 42));
        const int pl = 44, pr = 40, pt = 14, pb = 20;
        const double pw = qMax(20, width() - pl - pr);
        const double ph = qMax(20, height() - pt - pb);

        double tmin = 15.0, tmax = 55.0;
        if (!pts_.empty()) {
            tmin = 1e9; tmax = -1e9;
            for (const auto &s : pts_) {
                tmin = qMin(tmin, qMin(s.tempC, s.spC));
                tmax = qMax(tmax, qMax(s.tempC, s.spC));
            }
            tmin -= 3.0; tmax += 3.0;
            if (tmax - tmin < 10.0) { double m = 0.5 * (tmin + tmax); tmin = m - 5.0; tmax = m + 5.0; }
        }
        for (int k = 0; k <= 4; ++k) {
            double y = pt + ph * k / 4.0;
            p.setPen(QColor(30, 41, 59)); p.drawLine(QPointF(pl, y), QPointF(pl + pw, y));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(2, y - 8, pl - 6, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(tmax - (tmax - tmin) * k / 4.0, 'f', 0) + "C");
            p.setPen(QColor(100, 116, 139));
            p.drawText(QRectF(pl + pw + 4, y - 8, pr - 4, 16), Qt::AlignLeft | Qt::AlignVCenter, QString::number(100 - k * 25) + "%");
        }
        p.setPen(QColor(71, 85, 105)); p.drawRect(QRectF(pl, pt, pw, ph));
        if (pts_.size() < 2) return;

        auto yT = [&](double v) { return pt + ph * (1.0 - (v - tmin) / (tmax - tmin)); };
        auto yP = [&](double v) { return pt + ph * (1.0 - qBound(0.0, v, 100.0) / 100.0); };
        QPainterPath pT, pSp, pO1, pO2;
        for (size_t i = 0; i < pts_.size(); ++i) {
            double x = pl + pw * static_cast<double>(i) / static_cast<double>(pts_.size() - 1);
            if (i == 0) {
                pT.moveTo(x, yT(pts_[i].tempC)); pSp.moveTo(x, yT(pts_[i].spC));
                pO1.moveTo(x, yP(pts_[i].out1)); pO2.moveTo(x, yP(pts_[i].out2));
            } else {
                pT.lineTo(x, yT(pts_[i].tempC)); pSp.lineTo(x, yT(pts_[i].spC));
                pO1.lineTo(x, yP(pts_[i].out1)); pO2.lineTo(x, yP(pts_[i].out2));
            }
        }
        p.setPen(QPen(QColor(239, 68, 68), 1.5)); p.drawPath(pO1);
        p.setPen(QPen(QColor(34, 197, 94), 1.5)); p.drawPath(pO2);
        p.setPen(QPen(QColor(245, 158, 11), 2.0, Qt::DashLine)); p.drawPath(pSp);
        p.setPen(QPen(QColor(56, 189, 248), 2.5)); p.drawPath(pT);
    }
private:
    std::deque<PlotSample> pts_;
};

class MainWindow : public QMainWindow {
public:
    MainWindow() {
        setWindowTitle(QString::fromUtf8("KONTAKTS | NANO-P03 THERM/1 (C++ Qt)"));
        resize(1240, 820);
        auto *c = new QWidget(this);
        auto *root = new QVBoxLayout(c); root->setContentsMargins(0, 0, 0, 0);

        auto *hdr = new QWidget(); hdr->setStyleSheet("background:#102a43; color:white;");
        auto *hl = new QVBoxLayout(hdr);
        auto *ht = new QLabel(QString::fromUtf8("KONTAKTS  |  NANO-P03 THERM/1 — Термостат и PID-регулятор (C++/Qt)"));
        ht->setStyleSheet("font-size:16px; font-weight:bold; color:white;");
        hl->addWidget(ht);
        root->addWidget(hdr);

        auto *bar = new QHBoxLayout(); bar->setContentsMargins(8, 6, 8, 2);
        cbPort_ = new QComboBox(); cbPort_->setEditable(true); cbPort_->setMinimumWidth(90);
        auto *bRef = new QPushButton(QString::fromUtf8("Обновить"));
        btnConn_ = new QPushButton(QString::fromUtf8("Подключить"));
        chkStream_ = new QCheckBox(QString::fromUtf8("Поток 250 мс")); chkStream_->setChecked(true);
        lblConn_ = new QLabel(QString::fromUtf8("Отключено"));
        bar->addWidget(new QLabel(QString::fromUtf8("Порт:"))); bar->addWidget(cbPort_); bar->addWidget(bRef);
        bar->addWidget(btnConn_); bar->addWidget(chkStream_);
        for (const QString &cmd : {"RUN 1", "RUN 0", "ACK", "DIAG", "REGS"}) {
            auto *b = new QPushButton(cmd);
            connect(b, &QPushButton::clicked, this, [this, cmd]{ sendCmd(cmd); });
            bar->addWidget(b);
        }
        bar->addStretch(); bar->addWidget(lblConn_);
        root->addLayout(bar);

        connect(bRef, &QPushButton::clicked, this, [this]{ refreshPorts(); });
        connect(btnConn_, &QPushButton::clicked, this, [this]{ if (ser_.isOpen()) disconnectSer(); else connectSer(); });
        connect(chkStream_, &QCheckBox::clicked, this, [this]{ if (ser_.isOpen()) sendCmd(chkStream_->isChecked() ? "STREAM 250" : "STREAM 0"); });
        connect(&ser_, &QSerialPort::readyRead, this, [this]{ onReadyRead(); });

        auto *body = new QHBoxLayout(); body->setContentsMargins(8, 4, 8, 8);
        auto *left = new QVBoxLayout();
        auto *right = new QVBoxLayout();

        auto *gbSt = new QGroupBox(QString::fromUtf8("Индикация ZYA0031 (JP12)"));
        auto *sg = new QGridLayout(gbSt);
        lamp_ = new LampWidget(); sg->addWidget(lamp_, 0, 0, 4, 1);
        lblTemp_ = new QLabel("--.-- C"); lblTemp_->setStyleSheet("font-size:22px; font-weight:bold; font-family:Consolas;");
        lblSp_ = new QLabel("SP: --.-- C");
        lblDiag_ = new QLabel("DIAG: -"); lblDiag_->setWordWrap(true);
        sg->addWidget(lblTemp_, 0, 1); sg->addWidget(lblSp_, 1, 1);
        sg->addWidget(new QLabel(QString::fromUtf8("Кр=Нагрев  Жёлт=Активен  Зел=Охл/Ст2")), 2, 1);
        sg->addWidget(lblDiag_, 3, 1);
        left->addWidget(gbSt);

        auto *gbMode = new QGroupBox(QString::fromUtf8("Топология / Выход / Закон / Датчик"));
        auto *ml = new QVBoxLayout(gbMode);
        auto addRow = [&](const QString &lbl, const QStringList &items, const QString &prefix) {
            auto *r = new QHBoxLayout(); r->addWidget(new QLabel(lbl));
            for (const QString &it : items) {
                auto *b = new QPushButton(it);
                connect(b, &QPushButton::clicked, this, [this, prefix, it]{ sendCmd(prefix + " " + it); });
                r->addWidget(b);
            }
            ml->addLayout(r);
        };
        addRow("TOP:", {"1H", "1C", "2HC", "2ST"}, "TOPOLOGY");
        addRow("OUT:", {"PWM", "SLOW", "RELAY"}, "OUTTYPE");
        addRow("CTRL:", {"ONOFF", "PID", "MANUAL"}, "CTRL");
        addRow("SRC:", {"NTC", "PLANT", "SIM"}, "SENSOR");
        left->addWidget(gbMode);

        auto *gbPid = new QGroupBox(QString::fromUtf8("SP / PID / AUTOTUNE / Задержки / EEPROM"));
        auto *pg = new QGridLayout(gbPid);
        edSp_ = new QLineEdit("35.0"); edKp_ = new QLineEdit("12.0"); edKi_ = new QLineEdit("0.40"); edKd_ = new QLineEdit("4.0");
        edDel_ = new QLineEdit("0 0 0 2");
        auto *bSp = new QPushButton("SP"); auto *bPid = new QPushButton("PID"); auto *bDel = new QPushButton("DELAY");
        connect(bSp, &QPushButton::clicked, this, [this]{ sendCmd("SP " + edSp_->text().trimmed()); });
        connect(bPid, &QPushButton::clicked, this, [this]{ sendCmd("PID " + edKp_->text().trimmed() + " " + edKi_->text().trimmed() + " " + edKd_->text().trimmed()); });
        connect(bDel, &QPushButton::clicked, this, [this]{ sendCmd("DELAY " + edDel_->text().trimmed()); });
        pg->addWidget(new QLabel("SP:"), 0, 0); pg->addWidget(edSp_, 0, 1); pg->addWidget(bSp, 0, 2);
        pg->addWidget(new QLabel("Kp/Ki/Kd:"), 1, 0);
        auto *pr = new QHBoxLayout(); pr->addWidget(edKp_); pr->addWidget(edKi_); pr->addWidget(edKd_);
        pg->addLayout(pr, 1, 1); pg->addWidget(bPid, 1, 2);
        pg->addWidget(new QLabel("DELAY:"), 2, 0); pg->addWidget(edDel_, 2, 1); pg->addWidget(bDel, 2, 2);
        auto *ar = new QHBoxLayout();
        for (const QString &ac : {"AUTOTUNE START 80 0.5", "AUTOTUNE APPLY TL", "EEPROM SAVE", "EEPROM LOAD"}) {
            auto *b = new QPushButton(ac.left(14));
            connect(b, &QPushButton::clicked, this, [this, ac]{ sendCmd(ac); });
            ar->addWidget(b);
        }
        pg->addLayout(ar, 3, 0, 1, 3);
        left->addWidget(gbPid);
        left->addStretch();

        plot_ = new PlotWidget();
        lblStatus_ = new QLabel("STATE: -"); lblStatus_->setStyleSheet("font-family:Consolas; font-weight:bold;");
        auto *bClrP = new QPushButton(QString::fromUtf8("Очистить график"));
        connect(bClrP, &QPushButton::clicked, this, [this]{ plot_->clear(); });
        auto *ph = new QHBoxLayout(); ph->addWidget(lblStatus_, 1); ph->addWidget(bClrP);
        right->addLayout(ph);
        right->addWidget(plot_, 3);

        log_ = new QPlainTextEdit(); log_->setReadOnly(true);
        log_->setStyleSheet("background:#0f172a; color:#e2e8f0; font-family:Consolas,monospace;");
        right->addWidget(log_, 2);
        auto *rr = new QHBoxLayout();
        edRaw_ = new QLineEdit();
        auto *bRaw = new QPushButton(QString::fromUtf8("Отправить"));
        connect(edRaw_, &QLineEdit::returnPressed, this, [this]{ if (!edRaw_->text().trimmed().isEmpty()) { sendCmd(edRaw_->text().trimmed()); edRaw_->clear(); } });
        connect(bRaw, &QPushButton::clicked, this, [this]{ if (!edRaw_->text().trimmed().isEmpty()) { sendCmd(edRaw_->text().trimmed()); edRaw_->clear(); } });
        rr->addWidget(edRaw_, 1); rr->addWidget(bRaw);
        right->addLayout(rr);

        body->addLayout(left); body->addLayout(right, 1);
        root->addLayout(body, 1);
        setCentralWidget(c);
        refreshPorts();
    }

    ~MainWindow() override { disconnectSer(); }

private:
    QSerialPort ser_;
    QByteArray rxBuf_;
    therm::ThermState st_;
    QComboBox *cbPort_;
    QPushButton *btnConn_;
    QCheckBox *chkStream_;
    QLabel *lblConn_, *lblTemp_, *lblSp_, *lblDiag_, *lblStatus_;
    QLineEdit *edSp_, *edKp_, *edKi_, *edKd_, *edDel_, *edRaw_;
    LampWidget *lamp_;
    PlotWidget *plot_;
    QPlainTextEdit *log_;

    void refreshPorts() {
        QString cur = cbPort_->currentText();
        cbPort_->clear();
        for (const auto &i : QSerialPortInfo::availablePorts()) cbPort_->addItem(i.portName());
        if (!cur.isEmpty()) cbPort_->setCurrentText(cur);
    }

    void connectSer() {
        QString port = QString::fromStdString(therm::normalizePort(cbPort_->currentText().toStdString()));
        ser_.setPortName(port); ser_.setBaudRate(115200);
        if (!ser_.open(QIODevice::ReadWrite)) { QMessageBox::critical(this, "UART", ser_.errorString()); return; }
        ser_.setDataTerminalReady(true); ser_.setRequestToSend(true);
        btnConn_->setText(QString::fromUtf8("Отключить")); lblConn_->setText(port);
        QTimer::singleShot(1800, this, [this]{
            if (!ser_.isOpen()) return;
            sendCmd("DIAG");
            if (chkStream_->isChecked()) sendCmd("STREAM 250");
        });
    }

    void disconnectSer() {
        if (ser_.isOpen()) {
            ser_.write("STREAM 0\n"); ser_.close();
            btnConn_->setText(QString::fromUtf8("Подключить")); lblConn_->setText(QString::fromUtf8("Отключено"));
        }
    }

    void sendCmd(const QString &cmd) {
        if (!ser_.isOpen()) return;
        ser_.write((cmd.trimmed() + "\n").toLatin1());
        log_->appendPlainText("> " + cmd.trimmed());
    }

    void onReadyRead() {
        rxBuf_.append(ser_.readAll());
        int idx;
        while ((idx = rxBuf_.indexOf('\n')) >= 0) {
            QString qln = QString::fromLatin1(rxBuf_.left(idx).trimmed());
            rxBuf_.remove(0, idx + 1);
            if (qln.isEmpty()) continue;
            std::string ln = qln.toStdString();
            if (!(qln.startsWith("STATE ") && chkStream_->isChecked())) log_->appendPlainText("< " + qln);
            if (therm::parseState(ln, st_)) {
                plot_->addSample({st_.tempC, st_.spC, st_.out1, st_.out2});
                lblTemp_->setText(QString::number(st_.tempC, 'f', 2) + " C");
                lblSp_->setText(QString("SP: %1 C (%2)").arg(st_.spC, 0, 'f', 2).arg(st_.running ? "RUN" : "STOP"));
                lblStatus_->setText(QString("%1 | %2 | %3 | %4 | OUT1=%5% OUT2=%6% | P=%7 I=%8 D=%9 | FLT=%10")
                    .arg(QString::fromStdString(st_.ctrl), QString::fromStdString(st_.topology), QString::fromStdString(st_.outType), QString::fromStdString(st_.src))
                    .arg(st_.out1, 0, 'f', 1).arg(st_.out2, 0, 'f', 1)
                    .arg(st_.pTerm, 0, 'f', 1).arg(st_.iTerm, 0, 'f', 1).arg(st_.dTerm, 0, 'f', 1)
                    .arg(QString::fromStdString(st_.fault)));
                QColor yc = (st_.fault != "NONE") ? QColor(239, 68, 68) : (st_.blk ? QColor(245, 158, 11) : (st_.act ? QColor(250, 204, 21) : QColor(64, 56, 16)));
                lamp_->setState(st_.p1 > 0, yc, st_.p2 > 0);
            } else if (therm::parseDiag(ln, st_)) {
                lblDiag_->setText(QString("VCC=%1mV | MCU=%2C (ADC8=%3) | RTC=%4")
                    .arg(st_.vccMv).arg(st_.mcuTempC, 0, 'f', 1).arg(st_.adc8).arg(QString::fromStdString(st_.rtcStr)));
            }
        }
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    MainWindow w;
    w.show();
    return app.exec();
}
