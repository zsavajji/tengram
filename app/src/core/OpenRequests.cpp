#include "core/OpenRequests.h"

#include "core/ContactRow.h"

#include <bb/data/JsonDataAccess>
#include <QDebug>
#include <QRegExp>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

using namespace bb::system;

// An invocation that started the app is delivered once the event loop runs: main() connects before exec().
OpenRequests::OpenRequests(InvokeManager *manager, QObject *parent)
    : QObject(parent)
{
    connect(manager, SIGNAL(invoked(const bb::system::InvokeRequest &)), this,
            SLOT(invoked(const bb::system::InvokeRequest &)));
}

void OpenRequests::invoked(const InvokeRequest &request)
{
    if (request.target() == "com.zsavajji.tengram.contact") {
        const ContactRow row(QString::fromUtf8(request.data()));
        qDebug() << "contact row:" << (row.phone.isEmpty() ? "not one of ours" : row.call.isEmpty() ? "chat" : "call");
        if (!row.phone.isEmpty())
            emit contact(row.phone, row.call);
        return;
    }
    if (request.action() == "bb.action.SHARE") {
        qDebug() << "shared:" << request.mimeType() << request.uri() << request.data().left(200);
        // The system's multi-file share: mime filelist/..., data a JSON array of objects with a uri.
        if (request.mimeType().startsWith("filelist/")) {
            bb::data::JsonDataAccess json;
            const QVariantList list = json.loadFromBuffer(request.data()).toList();
            QStringList paths;
            foreach (const QVariant &item, list) {
                const QString uri = item.toMap().value("uri").toString();
                if (uri.startsWith("file://"))
                    paths << QUrl::fromPercentEncoding(uri.mid(7).toUtf8());
            }
            if (paths.size() > 1)
                emit sharedFiles(paths);
            else if (paths.size() == 1)
                emit shared(paths.first(), QString());
            return;
        }
        const QString path = request.uri().scheme() == "file" ? request.uri().toLocalFile() : QString();
        const QString text = path.isEmpty() ? QString::fromUtf8(request.data()) : QString();
        if (!path.isEmpty() || !text.trimmed().isEmpty())
            emit shared(path, text);
        return;
    }
    if (request.action() == "com.zsavajji.tengram.LINK") {
        emit link(QString::fromUtf8(request.data()));
        return;
    }
    if (request.action() != "bb.action.OPEN" && request.action() != "bb.action.VIEW"
        && request.action() != "com.zsavajji.tengram.CHAT")
        return;
    qDebug() << "invoked:" << request.action() << request.mimeType() << request.uri()
             << request.data();
    // A chat's item is chat_ plus TDLib's id in decimal, n for the minus sign (a Hub item id takes only letters, digits,
    // _). A call's item opens nothing: the call screen comes by itself.
    if ((request.uri().toString() + " " + QString::fromUtf8(request.data())).contains("call_chat_"))
        return;
    QRegExp item("chat_(n?[0-9]+)");
    if (item.indexIn(request.uri().toString() + " " + QString::fromUtf8(request.data())) >= 0) {
        QString chat = item.cap(1);
        if (chat.startsWith(QLatin1Char('n')))
            chat[0] = QLatin1Char('-');
        emit openChat(chat);
    }
}
