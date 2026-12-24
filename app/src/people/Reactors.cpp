#include "people/Reactors.h"

#include "core/EngineLink.h"
#include "core/colors.h"
#include "core/dates.h"

#include <bb/system/LocaleHandler>
#include <bb/utility/i18n/Formatting>
#include <QVariantMap>

using namespace bb::utility::i18n;

// Telegram's count is shown; at most 500 are read, 50 a call.
static const int kReactorsMax = 500;

Reactors::Reactors(QObject *parent)
    : QObject(parent)
    , m_model(new bb::cascades::ArrayDataModel(this))
    , m_total(0)
    , m_loaded(false)
    , m_failed(false)
{
}

QObject *Reactors::link() const
{
    return m_engine;
}

void Reactors::setLink(QObject *link)
{
    m_engine = qobject_cast<EngineLink *>(link);
    if (m_engine) {
        connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
                SLOT(onReplied(QString, QString, QVariant)));
        connect(m_engine, SIGNAL(failureChanged()), this, SLOT(onFailure()));
        connect(m_engine, SIGNAL(connectedChanged()), this, SLOT(onConnected()));
        connect(m_engine, SIGNAL(photo(QString, QString)), this, SLOT(onPhoto(QString, QString)));
    }
}

void Reactors::ask(const QString &chat, const QString &id)
{
    m_command = "msg.reactors";
    m_chat = chat;
    m_message = id;
    askFrom(QString());
}

void Reactors::askInfo(const QString &chat, const QString &id)
{
    m_command = "msg.info";
    m_chat = chat;
    m_message = id;
    askFrom(QString());
}

void Reactors::askFrom(const QString &offset)
{
    if (!m_engine)
        return;
    QVariantMap args;
    args["chat"] = m_chat;
    args["id"] = m_message;
    if (m_command == "msg.reactors")
        args["offset"] = offset;
    m_request = m_engine->request(m_command, args);
}

// A page opened while the engine (re)starts gets no_engine and nothing would ask again.
void Reactors::onConnected()
{
    if (!m_engine || !m_engine->connected() || m_loaded || m_message.isEmpty())
        return;
    m_failed = false;
    emit changed();
    askFrom(QString());
}

void Reactors::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    if (cmd != m_command || id != m_request)
        return;
    m_request.clear();
    const QVariantMap r = result.toMap();
    if (cmd == "msg.info")
        fillInfo(r);
    foreach (const QVariant &p, r["people"].toList())
        addPerson(p.toMap());
    m_total = r["total"].toInt();
    m_loaded = true;
    m_failed = false;
    emit changed();
    const QString next = r["next"].toString();
    if (!next.isEmpty() && m_model->size() < kReactorsMax)
        askFrom(next);
}

static QString timeText(uint ts)
{
    if (!ts)
        return QString();
    static const QLocale locale = bb::system::LocaleHandler(bb::system::LocaleType::Region).locale();
    const QDateTime when = QDateTime::fromTime_t(ts);
    const QDate today = QDate::currentDate();
    const QString time = locale.toString(when.time(), timeFormat(locale, DateFormat::Short));
    if (when.date() == today)
        return time;
    dayFormatter().applyCurrentTimeAsAnchor();
    return dayLabel(when, today, locale, dayFormatter()) + ", " + time;
}

void Reactors::addPerson(const QVariantMap &person)
{
    const bool me = person["me"].toBool();
    const QString name = me ? tr("You")
                            : person["name"].toString().isEmpty() ? tr("Unknown") : person["name"].toString();
    QVariantMap row;
    row["jid"] = person["jid"];
    row["kind"] = person["kind"];
    row["name"] = name;
    row["initials"] = initials(name);
    row["color"] = pickColor(person["jid"].toString(), kSenders, kSenderCount);
    row["emoji"] = person["emoji"];
    row["time"] = timeText(person["at"].toUInt());
    row["me"] = me;
    if (!person["photo"].toString().isEmpty())
        row["photo"] = person["photo"];
    m_model->append(QVariant(row));
}

void Reactors::addLine(const QString &line, const QString &time)
{
    QVariantMap row;
    row["line"] = line;
    row["time"] = time;
    m_model->append(QVariant(row));
}

// msg.info's lines; the people who read it, in a group, go under the last.
void Reactors::fillInfo(const QVariantMap &info)
{
    const int people = info["people"].toList().size();
    addLine(tr("Sent"), timeText(info["sent"].toUInt()));
    if (info["edited"].toUInt())
        addLine(tr("Edited"), timeText(info["edited"].toUInt()));
    if (info["played"].toBool())
        addLine(tr("Played"));
    if (people)
        addLine(tr("Read by (%1)").arg(people));
    else if (info["read"].toBool())
        addLine(tr("Read"), timeText(info["readAt"].toUInt()));
    else
        addLine(tr("Not read yet"));
    const QString why = info["read"].toBool() ? info["why"].toString() : QString();
    if (why == "old")
        addLine(tr("Telegram keeps the time a message was read for a few days only."));
    else if (why == "theirs")
        addLine(tr("This person doesn't show when they read messages."));
    else if (why == "ours")
        addLine(tr("Your privacy settings hide when you read messages, so you can't see when others do."));
}

// The failure carries no id: ours only while we wait for one. Rows already shown stay.
void Reactors::onFailure()
{
    if (!m_engine || m_request.isEmpty() || m_engine->failure().value("cmd").toString() != m_command)
        return;
    m_request.clear();
    m_failed = !m_loaded;
    emit changed();
}

// A person has a row for each reaction: every one gets the photo.
void Reactors::onPhoto(const QString &jid, const QString &path)
{
    for (int i = 0; i < m_model->size(); ++i) {
        QVariantMap row = m_model->value(i).toMap();
        if (row["kind"].toString() == "user" && row["jid"].toString() == jid) {
            row["photo"] = path;
            m_model->replace(i, row);
        }
    }
}
