#ifndef CALLLOG_H
#define CALLLOG_H

#include <bb/system/LocaleHandler>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// Made by QML in the page's attachedObjects so no engine connection outlives the page.
class CallLog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // Newest first: {chat, name, out, missed, video, detail, time}.
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY listChanged)
    // True while the last reply said more history follows (askMore()).
    Q_PROPERTY(bool more READ more NOTIFY listChanged)
    // The first row the last reply added: 0 when it replaced the list; the rows before it are unchanged.
    Q_PROPERTY(int from READ from NOTIFY listChanged)
public:
    explicit CallLog(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QVariantList list() const { return m_list; }
    bool loaded() const { return m_loaded; }
    bool more() const { return m_more; }
    int from() const { return m_from; }

    // Its reply replaces the list.
    Q_INVOKABLE void ask();
    // Its reply is added. Nothing unless more is true and no request is pending. (Not named more(): QML would find the
    // property.)
    Q_INVOKABLE void askMore();

signals:
    void listChanged();

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();

private:
    QVariantMap row(const QVariantMap &call) const;
    QString whenText(qint64 stamp) const;

    QPointer<EngineLink> m_engine;
    QVariantList m_list;
    bool m_loaded;
    bool m_wanted;
    bool m_more;
    int m_from;
    QString m_next;
    QHash<QString, QString> m_sent;
    QSet<QString> m_moreIds;
    bb::system::LocaleHandler m_region;
};

#endif
