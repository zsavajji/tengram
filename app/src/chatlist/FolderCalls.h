#ifndef FOLDERCALLS_H
#define FOLDERCALLS_H

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

class EngineLink;

// What FolderEditor and FolderLinks share: requests made by QML in a page's attachedObjects, each object told its own replies by id.
class FolderCalls : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
public:
    explicit FolderCalls(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);

signals:
    // A request of this object failed: the page words it from engine.failure.
    void failed(const QString &cmd);

protected:
    // The request's id, "" (and failed()) when the engine is down.
    QString send(const QString &cmd, const QVariantMap &args = QVariantMap());
    // A reply to one of our requests, with the arguments it was sent with.
    virtual void answered(const QString &cmd, const QVariantMap &args, const QVariant &result) = 0;

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();

private:
    struct Sent
    {
        QString cmd;
        QVariantMap args;
    };
    QPointer<EngineLink> m_engine;
    QHash<QString, Sent> m_sent;
};

#endif
