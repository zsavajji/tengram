#ifndef OPENREQUESTS_H
#define OPENREQUESTS_H

#include <bb/system/InvokeManager>
#include <bb/system/InvokeRequest>
#include <QObject>
#include <QString>
#include <QStringList>

// A Hub tap starts or resumes the app with bb.action.OPEN or VIEW; the chat's item id rides in the URI or data. main.qml
// holds the signal until the chat list is up.
class OpenRequests : public QObject
{
    Q_OBJECT
public:
    // EngineLink's manager: one per app.
    OpenRequests(bb::system::InvokeManager *manager, QObject *parent = 0);

signals:
    void openChat(const QString &jid);
    // One of the two is empty.
    void shared(const QString &path, const QString &text);
    void sharedFiles(const QStringList &paths);

private slots:
    void invoked(const bb::system::InvokeRequest &request);
};

#endif
