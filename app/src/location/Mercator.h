#ifndef MERCATOR_H
#define MERCATOR_H

#include <math.h>

// A drag of the map picture moves its centre: Telegram's maps are Web Mercator, a world 256 * 2^zoom pixels wide. Plain C++
// so a host test checks it.

// Moves (lat, lon) in degrees by (dx, dy) logical pixels at that zoom: x east, y south. Latitude is held within ±85 (Web
// Mercator ends near 85.05), longitude wrapped into [-180, 180).
inline void mercatorPan(double &lat, double &lon, int zoom, double dx, double dy)
{
    const double pi = 3.14159265358979323846;
    const double world = 256.0 * pow(2.0, zoom);
    const double phi = lat * pi / 180;
    double x = (lon + 180) / 360 * world + dx;
    double y = (1 - log(tan(phi) + 1 / cos(phi)) / pi) / 2 * world + dy;
    lon = fmod(x / world * 360, 360.0);
    if (lon < 0)
        lon += 360;
    lon -= 180;
    lat = atan(sinh(pi * (1 - 2 * y / world))) * 180 / pi;
    if (lat > 85)
        lat = 85;
    if (lat < -85)
        lat = -85;
}

#endif
