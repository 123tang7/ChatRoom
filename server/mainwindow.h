#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStringList>
#include <QVector>

class ChatServer;
class QSpinBox;
class QPushButton;
class QLabel;
class QTableWidget;
class QPlainTextEdit;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void toggleServer();
    void appendLog(const QString &text);
    void onSessionsChanged(const QVector<QStringList> &rows);
    void onStateChanged(bool running);
    void clearLog();

private:
    QWidget *createHeader();
    QWidget *createBody();
    void updateStateUi(bool running);

    ChatServer *m_server = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QPushButton *m_toggleButton = nullptr;
    QLabel *m_stateLabel = nullptr;
    QLabel *m_countLabel = nullptr;
    QTableWidget *m_sessionTable = nullptr;
    QPlainTextEdit *m_logView = nullptr;
};

#endif // MAINWINDOW_H
