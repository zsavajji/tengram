#ifndef PROXIMITY_H
#define PROXIMITY_H

#include <bb/AbstractBpsEventHandler>
#include <QObject>
#include <QSet>

// The proximity sensor for the call screen: at the ear the screen goes black and takes no touch. acquire() and release()
// count; events start on the first acquire and stop on the last release. Holds the screen awake: an idle lock during a call
// would minimise the app and drop the audio. UI thread only.
// The black cover blocks touches inside the page only. guard() turns on the system's Screen Input Guard, which switches
// display and touchscreen off when a face is near and not when the phone lies face up. The cover stays for when the guard
// doesn't act.
class Proximity : public QObject, public bb::AbstractBpsEventHandler
{
    Q_OBJECT
    Q_PROPERTY(bool near READ isNear NOTIFY nearChanged)
public:
    explicit Proximity(QObject *parent = 0);
    ~Proximity();

    bool isNear() const { return m_near; }
    // By holder: one destroyed while holding is released by itself (Cascades QML has no Component.onDestruction). Twice by
    // one holder counts once. No default argument: moc's per-arity clones are a Qt 4 trap.
    Q_INVOKABLE void acquire(QObject *holder);
    Q_INVOKABLE void release(QObject *holder);
    // A page asks while the ear is where its sound goes (a voice note playing, a call not on the speaker, Settings' ear
    // sensor on). A destroyed holder stops asking.
    Q_INVOKABLE void guard(QObject *holder, bool on);
    // An audio_manager handle routed to the handset (0 if refused), for a player at the ear. While it exists the phone's
    // sound goes to the handset: dropEar() frees it when the player has gone back to its own.
    Q_INVOKABLE unsigned int earHandle();
    Q_INVOKABLE void dropEar();

    void event(bps_event_t *event);

signals:
    void nearChanged();

private slots:
    void holderGone(QObject *holder);
    void guardGone(QObject *holder);

private:
    void setNear(bool on);
    void drop();

    int m_users;
    QSet<QObject *> m_holders;
    QSet<QObject *> m_guards;
    bool m_near; // the sensor reads close, or the Screen Input Guard says a face is at the screen
    bool m_sensorNear;
    bool m_guardNear;
    unsigned int m_ear;
};

#endif
