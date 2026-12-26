#ifndef CONTACTBOOK_H
#define CONTACTBOOK_H

#include <QObject>
#include <QVariant>

class EngineLink;
class Settings;
class QThread;
class QTimer;
namespace bb { namespace pim { namespace contacts { class ContactService; } } }

// Reads the address book on its own thread (ContactService::contacts() blocks); the service is made in start() on that
// thread because it belongs to it.
class BookReader : public QObject
{
    Q_OBJECT
public:
    BookReader();

public slots:
    void start();
    // The first read, ms from now, asked once the scene is set so it doesn't compete with start-up.
    void readIn(int ms);

signals:
    // [{number, name}], one entry per number.
    void ready(const QVariantList &entries);

private slots:
    // Any change: read again 2 s after the last, as a sync fires in bursts. Not before the first read.
    void changed();
    void read();

private:
    bb::pim::contacts::ContactService *m_service;
    QTimer *m_timer;
    bool m_first;
};

// The phone's address book, sent to the engine (contacts.book) so a person saved on the Q10 shows under that name; only the
// UI has the permission. It goes only to our engine over loopback, kept in memory. Sent only while Settings > Privacy and
// security > Sync contacts is on, on read, on every connect, on change, when switched on, and after a root addon's install, which
// may be the one for our rows in Contacts. While it is off the engine is told so instead (contacts.rows).
class ContactBook : public QObject
{
    Q_OBJECT
public:
    ContactBook(EngineLink *engine, Settings *settings, QObject *parent = 0);
    ~ContactBook();
    void readAfter(int ms);

private slots:
    void onRead(const QVariantList &entries);
    void send();

private:
    EngineLink *m_engine;
    Settings *m_settings;
    QThread *m_thread;
    BookReader *m_reader;
    QVariantList m_entries;
};

#endif
