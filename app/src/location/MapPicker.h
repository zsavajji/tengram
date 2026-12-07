#ifndef MAPPICKER_H
#define MAPPICKER_H

#include <bb/system/InvokeManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

class EngineLink;

// The send-location page's state: the phone's position (location.get), the map (map.get, a PNG Telegram draws around a
// point) and the point under the pin, moved by dragging (Mercator.h), the zoom buttons or an address search.
// The position comes from GPS alone (BlackBerry's Wi-Fi position server is gone): minutes, and indoors never. So the page
// never waits: the map starts where the phone last was (location.last, else the centre kept in settings.ini) and the first
// fix moves it unless the user already has (follow).
// Sends go through the engine's request(), so a refusal reaches the chat page's toast.
class MapPicker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // "" until a map arrives; only the latest map.get is shown.
    Q_PROPERTY(QString picture READ picture NOTIFY pictureChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Slow once it has taken 30 s.
    Q_PROPERTY(bool searching READ searching NOTIFY changed)
    Q_PROPERTY(bool slow READ slow NOTIFY changed)
    Q_PROPERTY(bool located READ located NOTIFY changed)
    // The centre is the phone's position: nothing has moved the map since the fix.
    Q_PROPERTY(bool mine READ mine NOTIFY changed)
    // "", "location_off" (Location Services off or not allowed), "no_fix" (the engine is away) or "map" (the latest map
    // didn't come). An error leaves the map shown.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString accuracyText READ accuracyText NOTIFY changed)
    Q_PROPERTY(int zoom READ zoom NOTIFY changed)
    // Maps of title, detail, lat, lon; empty before a search, after goTo() and when nothing was found. placesNote after a
    // search: "" found, "none", "offline" or "failed".
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)
    Q_PROPERTY(QString placesNote READ placesNote NOTIFY placesChanged)
public:
    explicit MapPicker(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QString picture() const { return m_picture; }
    bool busy() const { return !m_locateId.isEmpty() || !m_mapId.isEmpty() || !m_findId.isEmpty(); }
    bool searching() const { return !m_locateId.isEmpty(); }
    bool slow() const { return m_slow; }
    bool located() const { return m_located; }
    bool mine() const { return m_mine; }
    QString problem() const { return m_problem; }
    QString accuracyText() const { return m_accuracyText; }
    int zoom() const { return m_zoom; }
    QVariantList places() const { return m_places; }
    QString placesNote() const { return m_placesNote; }

    // chat is the jid given to map.get. Shows the last known map at once and asks for the position.
    Q_INVOKABLE void start(const QString &chat);
    // The answer recentres the map ("where am I").
    Q_INVOKABLE void locate();
    // The picture was dragged by that share of its side (positive right and down): the centre moves the other way, and is
    // then not the phone's position.
    Q_INVOKABLE void moved(qreal dx, qreal dy);
    Q_INVOKABLE void reload();
    // One zoom step in (1) or out (-1), within 13 to 18.
    Q_INVOKABLE void zoomBy(int step);
    Q_INVOKABLE void find(const QString &text);
    Q_INVOKABLE void goTo(int index);
    Q_INVOKABLE void clearPlaces();
    // location.send of the phone's position with accuracy while mine, else of the pin's point; topic when above 0, thread
    // and quote (a message id) when not "". Whether the request went out.
    Q_INVOKABLE bool sendPoint(const QString &chat, int topic, const QString &thread, const QString &quote);
    // location.live of the phone's position for period seconds (0 until turned off). False when the position isn't known or
    // the request didn't go out.
    Q_INVOKABLE bool sendLive(const QString &chat, int topic, const QString &thread, const QString &quote, int period);
    Q_INVOKABLE void openSettings();

signals:
    void pictureChanged();
    void changed();
    void placesChanged();

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailed(const QString &id, const QString &cmd, const QString &code);
    void onFullscreen();

private:
    void askMap();
    void askPosition();
    void centre(double lat, double lon);
    void keep() const;
    void setPlaces(const QVariantList &places, const QString &note);

    QPointer<EngineLink> m_engine;
    bb::system::InvokeManager m_invoker;
    QString m_chat;
    QString m_picture;
    QString m_problem;
    QString m_accuracyText;
    QString m_lastId;
    QString m_locateId;
    QString m_mapId; // the latest map.get; an older one's answer is not shown
    QString m_findId;
    QVariantList m_places;
    QString m_placesNote;
    double m_lat, m_lon;
    double m_fixLat, m_fixLon;
    int m_accuracy;
    int m_zoom;
    bool m_centred;
    bool m_located;
    bool m_mine;
    bool m_follow; // the map goes where the phone is found, until the user moves it
    bool m_slow;
};

#endif
