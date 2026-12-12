#include "chatlist/ChatPicker.h"

#include "core/ChatsDb.h"
#include "core/colors.h"

#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QtConcurrentRun>

// The worker's own connection: made and dropped inside one run, so no thread pool thread ever meets another's.
static const char *const kReaderDb = "chatpicker-reader";

// A worker runs this: [{jid, kind, name, photo}], the latest chat first.
static QVariantList readChats()
{
    QVariantList out;
    {
        QSqlDatabase db = ChatsDb::open(kReaderDb);
        if (db.isOpen()) {
            QSqlQuery q(db);
            if (!q.exec("SELECT jid, kind, name, photo FROM chats ORDER BY last_ts DESC")) {
                qWarning() << "chatpicker:" << q.lastError().text();
            } else {
                while (q.next()) {
                    QVariantMap c;
                    c["jid"] = q.value(0).toString();
                    c["kind"] = q.value(1).toInt();
                    c["name"] = q.value(2).toString();
                    c["photo"] = q.value(3).toString();
                    out << c;
                }
            }
        }
    }
    QSqlDatabase::removeDatabase(kReaderDb);
    return out;
}

ChatPicker::ChatPicker(QObject *parent)
    : QObject(parent)
    , m_model(new bb::cascades::ArrayDataModel(this))
    , m_loaded(false)
{
    connect(&m_watcher, SIGNAL(finished()), this, SLOT(onRead()));
}

void ChatPicker::setChosen(const QVariantList &jids)
{
    m_chosen.clear();
    m_order.clear();
    foreach (const QVariant &v, jids) {
        const QString jid = v.toString();
        if (!m_chosen.contains(jid)) {
            m_chosen.insert(jid);
            m_order << jid;
        }
    }
    emit chosenChanged();
}

void ChatPicker::loadAll(const QVariantList &chosenJids)
{
    setChosen(chosenJids);
    m_watcher.setFuture(QtConcurrent::run(readChats));
}

void ChatPicker::loadList(const QVariantList &chats, const QVariantList &chosenJids)
{
    setChosen(chosenJids);
    fill(chats);
}

void ChatPicker::onRead()
{
    fill(m_watcher.result());
}

// Adds the tile's initials and the chat-list colour to each chat.
void ChatPicker::fill(const QVariantList &chats)
{
    m_all.clear();
    foreach (const QVariant &v, chats) {
        QVariantMap c = v.toMap();
        c["initials"] = initials(c["name"].toString());
        c["color"] = pickColor(c["jid"].toString(), kSenders, kSenderCount);
        c["photo"] = c["photo"].toString();
        m_all << c;
    }
    m_loaded = true;
    filter(m_text);
    emit loadedChanged();
}

// ponytail: a linear pass per keystroke; fine for a few thousand chats.
void ChatPicker::filter(const QString &text)
{
    m_text = text;
    const QString t = text.trimmed();
    m_model->clear();
    foreach (const QVariant &v, m_all) {
        bool match = t.isEmpty();
        if (!match) {
            foreach (const QString &w, v.toMap()["name"].toString().split(' ', QString::SkipEmptyParts)) {
                if (w.startsWith(t, Qt::CaseInsensitive)) {
                    match = true;
                    break;
                }
            }
        }
        if (match) {
            QVariantMap row = v.toMap();
            row["chosen"] = m_chosen.contains(row["jid"].toString());
            m_model->append(row);
        }
    }
    emit shownChanged();
}

void ChatPicker::toggle(const QVariantList &indexPath)
{
    const int i = indexPath.value(0).toInt();
    if (i < 0 || i >= m_model->size())
        return;
    QVariantMap row = m_model->value(i).toMap();
    const QString jid = row["jid"].toString();
    const bool on = !m_chosen.contains(jid);
    if (on) {
        m_chosen.insert(jid);
        m_order << jid;
    } else {
        m_chosen.remove(jid);
        m_order.removeOne(jid);
    }
    row["chosen"] = on;
    m_model->replace(i, row);
    emit chosenChanged();
}

QVariantList ChatPicker::chosenChats() const
{
    QVariantList out;
    foreach (const QVariant &v, m_all) {
        const QVariantMap c = v.toMap();
        if (!m_chosen.contains(c["jid"].toString()))
            continue;
        QVariantMap chat;
        chat["jid"] = c["jid"];
        chat["name"] = c["name"];
        chat["kind"] = c["kind"];
        out << chat;
    }
    return out;
}
