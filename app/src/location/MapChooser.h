#ifndef MAPCHOOSER_H
#define MAPCHOOSER_H

#include <bb/system/InvokeManager>
#include <bb/system/SystemUiResult>
#include <QObject>
#include <QString>
#include <QStringList>

namespace bb {
namespace system {
class InvokeQueryTargetsReply;
}
}

// The Q10 has no maps app, so the list is what the system finds for a geo: link, plus Google Maps and OpenStreetMap in the
// browser. Made by QML in the chat page's attachedObjects.
class MapChooser : public QObject
{
    Q_OBJECT
public:
    explicit MapChooser(QObject *parent = 0);

    // An "Open with" dialog of the apps that open geo:<lat>,<lon> and the two web maps; opens the tapped one. name is ""
    // when none. A newer choose() replaces an older.
    Q_INVOKABLE void choose(double lat, double lon, const QString &name);

private slots:
    void onTargets();
    void onChosen(bb::system::SystemUiResult::Type result);
    void onInvoked();

private:
    void offer();
    void open(const QString &target, const QString &uri);

    bb::system::InvokeManager m_invoker;
    bb::system::InvokeQueryTargetsReply *m_reply;
    QString m_lat, m_lon, m_name;
    QStringList m_labels, m_targets;
};

#endif
