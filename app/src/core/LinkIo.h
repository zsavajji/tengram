#ifndef LINKIO_H
#define LINKIO_H

#include <QString>

// Socket helpers and the hello that the engine's audio and video links share. The owner keeps the descriptor so stop() can
// shut it down.
namespace LinkIo {

// False on close, error or receive timeout.
bool sendAll(int fd, const char *data, int size);
bool recvAll(int fd, char *data, int size);

// errno says why when false.
bool connectLoopback(int fd, int port);

// Sends the hello and reads the ok line (3 s at most) byte by byte so nothing behind it is swallowed. Logs why on failure,
// led by `prefix`.
bool hello(int fd, const QString &token, const char *marker, const char *key, const QString &callId,
           const char *prefix);

}

#endif
