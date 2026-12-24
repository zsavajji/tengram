#ifndef REACTORS_H
#define REACTORS_H

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <QObject>
#include <QPointer>
#include <QString>

class EngineLink;

// Who reacted to one message (msg.reactors), or how far one of ours got (msg.info): when it was sent and read, by whom in a small group. Made by QML in the page's attachedObjects so no engine connection outlives it.
class Reactors : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // Rows {jid, kind, name, initials, color, photo, emoji, me, time}, and msg.info's lines {line, time}; a model so a late photo replaces its rows alone.
    Q_PROPERTY(bb::cascades::DataModel *model READ model CONSTANT)
    // Can exceed the model's rows; true once the first page has come.
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    // The first page couldn't be had.
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
public:
    explicit Reactors(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    bb::cascades::DataModel *model() const { return m_model; }
    int total() const { return m_total; }
    bool loaded() const { return m_loaded; }
    bool failed() const { return m_failed; }

    Q_INVOKABLE void ask(const QString &chat, const QString &id);
    Q_INVOKABLE void askInfo(const QString &chat, const QString &id);

signals:
    void changed();

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();
    void onPhoto(const QString &jid, const QString &path);

private:
    void askFrom(const QString &offset);
    void addPerson(const QVariantMap &person);
    void addLine(const QString &line, const QString &time = QString());
    void fillInfo(const QVariantMap &info);

    QPointer<EngineLink> m_engine;
    bb::cascades::ArrayDataModel *m_model;
    int m_total;
    bool m_loaded;
    bool m_failed;
    QString m_command;
    QString m_chat;
    QString m_message;
    QString m_request; // the id of the request in flight, "" none
};

#endif
