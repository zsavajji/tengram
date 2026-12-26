#include "people/ContactBook.h"

#include <bb/pim/contacts/Contact>
#include <bb/pim/contacts/ContactAttribute>
#include <bb/pim/contacts/ContactListFilters>
#include <bb/pim/contacts/ContactService>
#include <QDebug>
#include <QThread>
#include <QTimer>

#include "core/EngineLink.h"
#include "settings/Settings.h"

using namespace bb::pim::contacts;

// ContactService advises at most 200 a page.
static const int PageSize = 200;
// ponytail: the engine's reader takes one line of at most 1 MiB, then the connection drops; an entry is 110 to 200 bytes,
// so 4000 fit and later numbers keep Telegram's name. Chunk the book if one is ever that large.
static const int MaxEntries = 4000;

BookReader::BookReader()
    : m_service(0),
      m_timer(new QTimer(this)),
      m_first(true)
{
    m_timer->setSingleShot(true);
    connect(m_timer, SIGNAL(timeout()), this, SLOT(read()));
}

void BookReader::start()
{
    m_service = new ContactService(this);
    connect(m_service, SIGNAL(contactsAdded(QList<int>)), this, SLOT(changed()));
    connect(m_service, SIGNAL(contactsChanged(QList<int>)), this, SLOT(changed()));
    connect(m_service, SIGNAL(contactsDeleted(QList<int>)), this, SLOT(changed()));
    connect(m_service, SIGNAL(contactsReset()), this, SLOT(changed()));
}

void BookReader::readIn(int ms)
{
    m_timer->start(ms);
}

void BookReader::changed()
{
    if (m_first)
        return;
    m_timer->start(2000);
}

void BookReader::read()
{
    m_first = false;
    QVariantList entries;
    int contacts = 0;
    ContactListFilters options;
    options.setLimit(PageSize);
    options.setHasAttribute(AttributeKind::Phone);
    options.setIncludeAttribute(AttributeKind::Phone);
    ContactId anchor = -1;
    for (;;) {
        const QList<Contact> page = m_service->contacts(options);
        if (page.isEmpty())
            break;
        foreach (const Contact &listed, page) {
            if (entries.size() >= MaxEntries)
                break;
            // The list gives partial contacts: one missing its numbers or name is asked for whole.
            // ponytail: one extra call per such contact.
            Contact c = listed;
            if (c.phoneNumbers().isEmpty() || c.displayName().isEmpty())
                c = m_service->contactDetails(listed.id());
            ++contacts;
            const QString name = c.displayName();
            foreach (const ContactAttribute &phone, c.phoneNumbers()) {
                if (name.isEmpty() || phone.value().isEmpty() || entries.size() >= MaxEntries)
                    break;
                QVariantMap entry;
                entry["number"] = phone.value();
                entry["name"] = name;
                entries << entry;
            }
        }
        if (page.size() < PageSize || entries.size() >= MaxEntries || page.last().id() == anchor)
            break;
        anchor = page.last().id();
        options.setAnchorId(anchor);
    }
    qDebug() << "contact book:" << contacts << "contacts," << entries.size() << "numbers";
    emit ready(entries);
}

ContactBook::ContactBook(EngineLink *engine, Settings *settings, QObject *parent)
    : QObject(parent),
      m_engine(engine),
      m_settings(settings),
      m_thread(new QThread),
      m_reader(new BookReader)
{
    BookReader *reader = m_reader;
    reader->moveToThread(m_thread);
    connect(m_thread, SIGNAL(started()), reader, SLOT(start()));
    connect(reader, SIGNAL(ready(QVariantList)), this, SLOT(onRead(QVariantList)), Qt::QueuedConnection);
    connect(m_engine, SIGNAL(connectedChanged()), this, SLOT(send()));
    connect(m_settings, SIGNAL(syncContactsChanged()), this, SLOT(send()));
    m_thread->start(QThread::LowPriority);
}

ContactBook::~ContactBook()
{
    m_thread->quit();
    m_thread->wait(2000);
    // The thread is deliberately not deleted: a QThread destroyed while it runs aborts the process, and this object lasts
    // as long as the app.
}

void ContactBook::readAfter(int ms)
{
    QMetaObject::invokeMethod(m_reader, "readIn", Qt::QueuedConnection, Q_ARG(int, ms));
}

void ContactBook::onRead(const QVariantList &entries)
{
    // ponytail: an empty read changes nothing: a refused permission or a PIM service not up yet looks like an empty book,
    // and sending it would rename everyone back. Deleting every contact keeps the old names; send an empty list if that
    // matters.
    if (entries.isEmpty()) {
        qDebug() << "contact book: empty read, kept as it was";
        return;
    }
    m_entries = entries;
    send();
}

// Also on every connect, for an engine that restarted or lost book.json.
void ContactBook::send()
{
    if (!m_engine->connected())
        return;
    // Never a default: the user turns the upload on. Off, nobody is known not to be on Telegram: our rows in Contacts are for all.
    if (!m_settings->syncContacts()) {
        m_engine->requestQuiet("contacts.rows", QVariantMap());
        return;
    }
    if (m_entries.isEmpty())
        return;
    QVariantMap args;
    args["entries"] = m_entries;
    m_engine->requestQuiet("contacts.book", args);
}
