#include "protocol.h"
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QTimer>
#include <QElapsedTimer>
#include <QByteArray>
#include <QPainter>
#include <QCloseEvent>
#include <QStringList>
#include <QSizePolicy>

class LedLamp final : public QWidget {
    int value=-1;
public:
    explicit LedLamp(QWidget *parent=nullptr):QWidget(parent) {setFixedSize(56,56);}
    void setState(int v) {value=v;update();}
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#334155"),2));
        p.setBrush(QColor(value<0?"#9ca3af":value?"#16a34a":"#475569"));
        p.drawEllipse(rect().adjusted(7,7,-7,-7));
    }
};

class BlinkWindow final: public QWidget {
    QSerialPort serial;
    QTimer watchdog;
    QElapsedTimer clock;
    QComboBox *ports;
    QPushButton *connectButton,*refreshButton,*applyButton,*runButton,*stopButton;
    QSpinBox *onBox,*offBox;
    QLabel *status,*note,*actual,*metrics,*ledText;
    LedLamp *lamp;
    QByteArray buffer,pendingCommand;
    bool session=false,ready=false,pending=false,handshakeSent=false,overflow=false;
    qint64 openedAt=0,deadline=0,lastQuery=0;
public:
    BlinkWindow() {
        setWindowTitle("KONTAKTS | NANO-P00.4 Blink Control - C++ / Qt");
        resize(710,540);setMinimumSize(620,520);
        setStyleSheet("QWidget { font-size: 13px; } QGroupBox { font-weight: bold; margin-top: 10px; padding: 10px; } "
                      "QGroupBox::title { subcontrol-origin: margin; left: 10px; } "
                      "QPushButton { min-height: 31px; padding: 4px 10px; } "
                      "QSpinBox, QComboBox { min-height: 28px; }");
        auto *root=new QVBoxLayout(this);root->setContentsMargins(20,18,20,16);root->setSpacing(10);
        auto *title=new QLabel("Blink Control");title->setStyleSheet("font-size: 25px; font-weight: bold;");root->addWidget(title);
        root->addWidget(new QLabel("ATmega328PB  /  UART0  /  115200 baud  /  C++ Qt"));
        auto *conn=new QGroupBox("Connection");
        auto *cg=new QGridLayout(conn);
        ports=new QComboBox;ports->setEditable(true);ports->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        refreshButton=new QPushButton("Refresh");
        connectButton=new QPushButton("Connect");
        status=new QLabel;status->setWordWrap(true);
        cg->addWidget(ports,0,0);cg->addWidget(refreshButton,0,1);cg->addWidget(connectButton,0,2);
        cg->addWidget(status,1,0,1,3);root->addWidget(conn);
        auto *timing=new QGroupBox("Timing  |  100 - 60000 ms");
        auto *tg=new QGridLayout(timing);
        onBox=new QSpinBox;offBox=new QSpinBox;
        for(auto *box:{onBox,offBox}) {box->setRange(100,60000);box->setValue(500);box->setSingleStep(100);box->setSuffix(" ms");}
        tg->addWidget(new QLabel("ON time"),0,0);tg->addWidget(new QLabel("OFF time"),0,1);
        tg->addWidget(onBox,1,0);tg->addWidget(offBox,1,1);
        applyButton=new QPushButton("Apply");tg->addWidget(applyButton,1,2);
        root->addWidget(timing);
        auto *actions=new QHBoxLayout;
        runButton=new QPushButton("Start blink");stopButton=new QPushButton("Stop blink");
        runButton->setStyleSheet("QPushButton:enabled{background:#166534;color:white;border:1px solid #14532d;border-radius:4px;}");
        stopButton->setStyleSheet("QPushButton:enabled{background:#991b1b;color:white;border:1px solid #7f1d1d;border-radius:4px;}");
        actions->addWidget(runButton);actions->addWidget(stopButton);root->addLayout(actions);
        auto *report=new QGroupBox("Device-reported state");
        auto *rg=new QGridLayout(report);
        lamp=new LedLamp;ledText=new QLabel;ledText->setStyleSheet("font-size:17px;font-weight:bold;");
        actual=new QLabel;metrics=new QLabel;
        actual->setWordWrap(true);metrics->setWordWrap(true);
        rg->addWidget(lamp,0,0,3,1);rg->addWidget(ledText,0,1);rg->addWidget(actual,1,1);rg->addWidget(metrics,2,1);
        rg->setColumnStretch(1,1);root->addWidget(report);
        note=new QLabel;note->setWordWrap(true);root->addWidget(note);root->addStretch();
        root->addWidget(new QLabel("KONTAKTS  |  NANO-P  /  Blink protocol v1"));
        connect(refreshButton,&QPushButton::clicked,this,[this]{refreshPorts();});
        connect(connectButton,&QPushButton::clicked,this,[this]{toggle();});
        connect(applyButton,&QPushButton::clicked,this,[this]{send("SET "+QByteArray::number(onBox->value())+" "+QByteArray::number(offBox->value()));});
        connect(runButton,&QPushButton::clicked,this,[this]{send("RUN");});
        connect(stopButton,&QPushButton::clicked,this,[this]{send("STOP");});
        connect(&serial,&QSerialPort::readyRead,this,[this]{readSerial();});
        connect(&serial,&QSerialPort::errorOccurred,this,[this](QSerialPort::SerialPortError e){
            if(session&&e!=QSerialPort::NoError) disconnectPort("Serial error: "+serial.errorString());
        });
        connect(&watchdog,&QTimer::timeout,this,[this]{poll();});
        clock.start();watchdog.start(50);
        ports->setEditText("COM4");disconnectPort("Disconnected");refreshPorts();
    }
protected:
    void closeEvent(QCloseEvent *event) override {
        watchdog.stop();disconnectPort("Disconnected");event->accept();
    }
private:
    void refreshPorts() {
        QString previous=ports->currentText();
        QStringList names;
        for(const auto &info:QSerialPortInfo::availablePorts()) names<<info.portName();
        names.sort(Qt::CaseInsensitive);ports->clear();ports->addItems(names);
        if(names.contains(previous)||names.isEmpty())ports->setEditText(previous);
        else if(names.contains("COM4"))ports->setCurrentText("COM4");
        else ports->setCurrentIndex(0);
    }
    void toggle() {
        if(session){disconnectPort("Disconnected");return;}
        serial.setPortName(ports->currentText().trimmed());
        serial.setBaudRate(QSerialPort::Baud115200);
        serial.setDataBits(QSerialPort::Data8);
        serial.setParity(QSerialPort::NoParity);
        serial.setStopBits(QSerialPort::OneStop);
        serial.setFlowControl(QSerialPort::NoFlowControl);
        if(!serial.open(QIODevice::ReadWrite)){disconnectPort("Open failed: "+serial.errorString());return;}
        // Match the tested clients: opening the port may reset the Nano.
        bool dtr=serial.setDataTerminalReady(true);
        bool rts=serial.setRequestToSend(false);
        session=true;ready=false;pending=false;handshakeSent=false;overflow=false;buffer.clear();
        openedAt=clock.elapsed();deadline=openedAt+6500;lastQuery=openedAt;
        connectButton->setText("Disconnect");ports->setEnabled(false);refreshButton->setEnabled(false);
        status->setText("Waiting for device handshake...");
        note->setText(dtr&&rts?"Opening the port may reset the Nano.":"DTR/RTS setup warning; attempting GET.");
        controls();
        if(serial.bytesAvailable())readSerial();
    }
    void controls() {
        bool enabled=ready&&!pending;
        for(auto *b:{runButton,stopButton,applyButton})b->setEnabled(enabled);
        onBox->setEnabled(enabled);offBox->setEnabled(enabled);
    }
    void send(const QByteArray &command) {
        if(!session||!serial.isOpen()||pending)return;
        pending=true;pendingCommand=command;deadline=clock.elapsed()+3000;controls();
        const QByteArray frame=command+'\n';
        qint64 written=serial.write(frame);
        if(!session)return; // errorOccurred may already have disconnected.
        if(written!=frame.size()){disconnectPort("Write failed: "+serial.errorString());return;}
        if(command!="GET")note->setText("Sent: "+QString::fromLatin1(command));
    }
    void poll() {
        if(!session)return;
        if(!serial.isOpen()){disconnectPort("Port closed");return;}
        qint64 now=clock.elapsed();
        if((!ready||pending)&&now>deadline){disconnectPort("Device response timeout");return;}
        if(!ready&&!handshakeSent&&now-openedAt>=1800){handshakeSent=true;send("GET");}
        if(ready&&!pending&&now-lastQuery>=2500){lastQuery=now;send("GET");}
    }
    void readSerial() {
        if(!session)return;
        const QByteArray bytes=serial.readAll();
        for(char c:bytes){
            if(c=='\n'){
                if(!overflow)handle(buffer.trimmed());
                buffer.clear();overflow=false;
            }else if(c!='\r'&&!overflow){
                if(buffer.size()<4096)buffer.append(c);else overflow=true;
            }
        }
    }
    void showLed(int value) {
        lamp->setState(value);
        ledText->setText(value<0?"UNKNOWN":value?"LED ON":"LED OFF");
    }
    void handle(const QByteArray &line) {
        DeviceState state;
        if(parseState(line.toStdString(),state)){
            bool updateInputs=!ready||pendingCommand.startsWith("SET ");
            ready=true;pending=false;pendingCommand.clear();lastQuery=clock.elapsed();
            if(updateInputs){onBox->setValue(state.onMs);offBox->setValue(state.offMs);}
            status->setText("Connected | device confirmed");
            actual->setText(QString("%1   |   ON %2 ms   |   OFF %3 ms")
                            .arg(state.running?"RUN":"STOP").arg(state.onMs).arg(state.offMs));
            double total=state.onMs+state.offMs;
            metrics->setText(QString("T = %1 ms   |   f = %2 Hz   |   D = %3%")
                            .arg(total,0,'f',0).arg(1000/total,0,'g',4).arg(100*state.onMs/total,0,'f',1));
            showLed(state.led?1:0);controls();note->setText("Device confirmed state. T / f / D are calculated.");
        }else if(ready&&(line=="LED ON"||line=="LED OFF")){
            showLed(line=="LED ON"?1:0);
        }else if(line.startsWith("ERR ")){
            pending=false;pendingCommand.clear();controls();note->setText(QString::fromLatin1(line));
        }
    }
    void disconnectPort(const QString &reason) {
        session=false;
        if(serial.isOpen())serial.close();
        ready=false;pending=false;pendingCommand.clear();buffer.clear();overflow=false;
        connectButton->setText("Connect");ports->setEnabled(true);refreshButton->setEnabled(true);
        controls();status->setText(reason);showLed(-1);actual->setText("No device state");
        metrics->setText("T / f / D: unknown");note->setText("Disconnect does not stop the running firmware.");
    }
};

int main(int argc,char *argv[]) {
    QApplication app(argc,argv);
    BlinkWindow window;window.show();
    return app.exec();
}
