// tgcalls' video as the engine sees it: the UI's camera in, the peer's video out, the keyframe requests both ways. Free
// of WebRTC's headers and defines.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace tgcalls::qnx {

// Where tgcalls logs, from any of its threads. Without one it logs nothing.
void setLog(std::function<void(const std::string &)> log);

// The peer's video: each H.264 access unit (Annex-B) as WebRTC assembled it, on WebRTC's decoder thread. rotation is
// clockwise degrees (0, 90, 180 or 270) from the RTP video-orientation extension; width and height are 0 when unknown.
using UnitSink = std::function<void(const std::uint8_t *data, std::size_t size, bool keyframe, int rotation, int width,
                                    int height)>;
// An empty function clears it; once this returns, no unit is delivered to the old one.
void setReceivedUnits(UnitSink sink);

// Our camera: one access unit (Annex-B) from the UI, rotation = the clockwise degrees (0, 90, 180 or 270) that turn it
// upright. Dropped when the call has no active capturer. Any thread; once a capturer is gone no unit reaches it.
void pushUnit(const std::uint8_t *data, std::size_t size, bool keyframe, int rotation);
// Called on WebRTC's encoder thread when it wants a keyframe from our camera (a new receiver, a lost packet): once for
// each run of delta units. An empty function clears it; once this returns, it is not called any more.
void setKeyframeRequests(std::function<void()> f);
// Called on WebRTC's encoder thread each time it sets our target rate, the sum over its layers in bit/s: what our camera
// should encode at. An empty function clears it; once this returns, it is not called any more.
void setTargetRates(std::function<void(int bitsPerSecond)> f);
// The size of the units pushUnit gets from now on. 640x480 until told. Any thread.
void setCameraSize(int width, int height);
// The UI's decoder lost its place: the next unit WebRTC hands the decoder is answered with a keyframe request to the
// sender. Any thread.
void requestPeerKeyframe();

}  // namespace tgcalls::qnx
