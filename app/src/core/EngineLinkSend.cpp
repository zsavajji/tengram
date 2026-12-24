#include "core/EngineLink.h"

#include <bb/data/JsonDataAccess>

using namespace bb::data;

// The requests out to the engine, one JSON object per line.
QString EngineLink::request(const QString &cmd, const QVariantMap &args)
{
    if (m_failure.value("cmd").toString() == cmd) {
        m_failure.clear();
        emit failureChanged();
    }
    if (!m_connected) {
        fail(cmd, "no_engine", tr("The engine isn't running."));
        return QString();
    }
    if (cmd == "call.hangup" && args["id"].toString().isEmpty()) {
        const QString start = m_starting.request();
        if (m_held.removeOne(start)) { // still waiting for the login: it never goes out
            m_pending.remove(start);
            m_sent.remove(start);
            m_starting.reset();
        } else {
            m_starting.drop();
        }
        endCall("hangup");
        return QString();
    }
    if (cmd == "call.start" && m_starting.dropped()) {
        fail(cmd, "busy", "the call hung up last is still being placed");
        return QString();
    }
    const QString id = post(cmd, args);
    if (cmd == "call.start" && (m_call.isEmpty() || m_call["state"].toString() == "ended")) {
        m_call = m_starting.begin(id, args);
        emit callChanged();
    }
    return id;
}

// Shows the call as over, before or without the engine's word.
void EngineLink::endCall(const QString &reason)
{
    if (m_call.isEmpty() || m_call["state"].toString() == "ended")
        return;
    m_call["state"] = "ended";
    m_call["reason"] = reason;
    emit callChanged();
}

// A request was answered: a call.start that failed ends the call shown for it. True when nobody needs to hear of the failure.
bool EngineLink::startAnswered(const QString &id, const QString &cmd, bool ok)
{
    if (cmd != "call.start")
        return false;
    if (m_starting.answered(id, ok))
        return true;
    if (!ok && m_call["id"].toString().isEmpty())
        endCall("failed");
    return false;
}

void EngineLink::endKey()
{
    const QString state = m_call["state"].toString();
    if (state.isEmpty() || state == "ended")
        return;
    QVariantMap args;
    args["id"] = m_call["id"];
    request(state == "ringing" ? "call.reject" : "call.hangup", args);
}

QString EngineLink::requestQuiet(const QString &cmd, const QVariantMap &args)
{
    if (!m_connected)
        return QString();
    const QString id = post(cmd, args);
    m_quiet.insert(id);
    return id;
}

QString EngineLink::post(const QString &cmd, const QVariantMap &args)
{
    QVariantMap map = args;
    const QString id = QString::number(++m_counter);
    map["@"] = id;
    map["cmd"] = cmd;
    m_pending.insert(id, cmd);
    m_sent.insert(id, map);
    send(map);
    return id;
}

// The engine says `linking` at every start until TDLib has logged in, and answers what needs the account `unlinked` meanwhile: a page
// opened in those seconds showed its failure and never asked again (the user, 2026-12-12: a forum opened 2 s after the start,
// "Couldn't load the topics"). Such a request waits and goes again when the link is ready. True when it was held.
bool EngineLink::holdUntilLinked(const QString &id, const QVariantMap &error)
{
    if (error["code"].toString() != "unlinked" || m_link["state"].toString() != "linking" || !m_sent.contains(id))
        return false;
    m_held << id;
    qDebug() << "engine:" << m_pending.value(id) << "waits for the login";
    return true;
}

// The link's state changed: held requests go again once it is ready, and fail as they came if it asks for a login.
void EngineLink::releaseHeld(const QString &state)
{
    if (m_held.isEmpty() || state == "linking")
        return;
    const QStringList held = m_held;
    m_held.clear();
    foreach (const QString &id, held) {
        if (state == "ready" && m_pending.contains(id)) {
            send(m_sent.value(id));
            continue;
        }
        const QString cmd = m_pending.take(id);
        m_sent.remove(id);
        emit failed(id, cmd, "unlinked");
        const bool quiet = startAnswered(id, cmd, false) | m_quiet.remove(id);
        if (!quiet)
            fail(cmd, "unlinked", "not logged in"); // the engine's words, as when it answers so
    }
}

// QML numbers are doubles, which JsonDataAccess doesn't write as integers; the engine's integer fields refuse them.
static QVariant wholeNumbers(const QVariant &v)
{
    if (v.type() == QVariant::Double) {
        const double d = v.toDouble();
        if (qAbs(d) < 9e15 && d == double(qlonglong(d)))
            return QVariant(qlonglong(d));
    } else if (v.type() == QVariant::Map) {
        QVariantMap m = v.toMap();
        for (QVariantMap::iterator it = m.begin(); it != m.end(); ++it)
            it.value() = wholeNumbers(it.value());
        return m;
    } else if (v.type() == QVariant::List) {
        QVariantList l = v.toList();
        for (int i = 0; i < l.size(); ++i)
            l[i] = wholeNumbers(l[i]);
        return l;
    }
    return v;
}

void EngineLink::send(const QVariantMap &map)
{
    QByteArray buf;
    JsonDataAccess json;
    json.saveToBuffer(wholeNumbers(map), &buf);
    // JsonDataAccess may indent; JSON escapes newlines in strings, so a raw one is layout. One object per line is the
    // framing.
    buf.replace('\n', "");
    buf.replace('\r', "");
    buf.append('\n');
    m_socket.write(buf);
}
