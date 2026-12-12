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
    return post(cmd, args);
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
    send(map);
    return id;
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
