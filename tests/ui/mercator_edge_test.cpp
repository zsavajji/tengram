// mercatorPan edge cases (no move, the poles, wrapping, far drags, zoom 0): run with tests/ui/run.sh
#include "Mercator.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static bool near(double a, double b, double eps) { return fabs(a - b) < eps; }

int main()
{
    double lat = 45, lon = 9;
    mercatorPan(lat, lon, 16, 0, 0);                   // no move
    assert(near(lat, 45, 1e-9) && near(lon, 9, 1e-9));
    // At zoom 0 the world is 256 px: half of it is 180 degrees, all of it comes back.
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 0, 128, 0);
    assert(near(lat, 0, 1e-9) && near(lon, -180, 1e-9));
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 0, -128, 0);
    assert(near(lon, -180, 1e-9));                      // east and west meet at -180
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 0, 256, 0);
    assert(near(lon, 0, 1e-9));
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 1, 512, 0);
    assert(near(lon, 0, 1e-9));                         // the same world at zoom 1 is 512 px
    // The longitude is in [-180, 180): 180 is -180, 190 is -170, -180 stays.
    lat = 0, lon = 180;
    mercatorPan(lat, lon, 16, 0, 0);
    assert(near(lon, -180, 1e-9));
    lat = 0, lon = -180;
    mercatorPan(lat, lon, 16, 0, 0);
    assert(near(lon, -180, 1e-9));
    lat = 0, lon = 190;
    mercatorPan(lat, lon, 16, 0, 0);
    assert(near(lon, -170, 1e-9));
    // A drag of many worlds wraps: 1e9 px at zoom 16 is -142.33 degrees from 0, either way round.
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 16, 1e9, 0);
    assert(near(lon, -142.327881, 1e-5));
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 16, -1e9, 0);
    assert(near(lon, 142.327881, 1e-5));
    // The poles are held at ±85, even the exact one, whose projection is infinite.
    lat = 90, lon = 0;
    mercatorPan(lat, lon, 16, 0, 0);
    assert(lat == 85 && near(lon, 0, 1e-9));
    lat = -90, lon = 0;
    mercatorPan(lat, lon, 16, 0, 0);
    assert(lat == -85);
    lat = 85, lon = 0;
    mercatorPan(lat, lon, 16, 0, -1);                   // north of the limit: held
    assert(lat == 85);
    // Near the equator at zoom 30 one pixel is about 1.3e-9 degrees; y runs south.
    lat = 0, lon = 0;
    mercatorPan(lat, lon, 30, 1, 1);
    assert(near(lon, 1.30967237e-9, 1e-15) && near(lat, -1.30967237e-9, 1e-15));
    // A zoom below 0 is not refused: the world is 128 px.
    lat = 10, lon = 10;
    mercatorPan(lat, lon, -1, 1, 1);
    assert(near(lat, 7.21947962, 1e-6) && near(lon, 12.8125, 1e-6));
    puts("mercator_edge_test: ok");
    return 0;
}
