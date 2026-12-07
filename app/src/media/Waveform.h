#ifndef WAVEFORM_H
#define WAVEFORM_H

#include <QByteArray>
#include <QVariant>

namespace Waveform {
// 32 bars, rounded, white on transparent so QML tints it with filterColor. values: 64 of 0 to 100, resampled if another
// length; empty gives minimum bars.
QVariant image(const QByteArray &values);
// The played part: only the first `bars` 64ths, laid over the grey whole.
QVariant image(const QByteArray &values, int bars);
}

#endif
