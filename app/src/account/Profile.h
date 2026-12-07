#ifndef PROFILE_H
#define PROFILE_H

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

class EngineLink;

class Profile : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // {name, about, phone, picture} with initials and color added.
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
public:
    explicit Profile(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QVariantMap info() const;

    Q_INVOKABLE void ask();
    // Each asks again when done; failed() follows a failure.
    Q_INVOKABLE void setName(const QString &name);
    Q_INVOKABLE void setAbout(const QString &about);
    Q_INVOKABLE void removePhoto();
    // A 640x640 JPEG of the picture at croppedPath (the picker's crop), centred, sent as the profile picture. False, and
    // nothing sent, when it can't be read.
    Q_INVOKABLE bool setPhoto(const QString &croppedPath);

signals:
    void infoChanged();
    void failed();

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();

private:
    void set(const QString &key, const QString &value);

    QPointer<EngineLink> m_engine;
    QVariantMap m_info;
    QString m_id;
    bool m_wanted;
};

#endif
