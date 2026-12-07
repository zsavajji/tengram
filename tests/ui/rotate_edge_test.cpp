// Nv12Rotate edge cases (turn counts past 3, four turns, minimal sizes, centreCrop corners): run with tests/ui/run.sh
#include "Nv12Rotate.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void crop(int w, int h, int vw, int vh, int ex, int ey, int ecw, int ech)
{
    int x, y, cw, ch;
    centreCrop(w, h, vw, vh, &x, &y, &cw, &ch);
    if (x != ex || y != ey || cw != ecw || ch != ech)
        printf("crop %dx%d in %dx%d: got %d %d %d %d\n", w, h, vw, vh, x, y, cw, ch);
    assert(x == ex && y == ey && cw == ecw && ch == ech);
}

int main()
{
    // Turn counts count mod 4: 4 is 0, 5 is 1, -1 is 3.
    const int w = 34, h = 18, ss = w + 2;
    static unsigned char sy[40 * 18], suv[40 * 9], ay[40 * 40], auv[40 * 40], by[40 * 40], buv[40 * 40];
    for (int i = 0; i < ss * h; i++) sy[i] = (unsigned char)(i * 37 + i / 251);
    for (int i = 0; i < ss * h / 2; i++) suv[i] = (unsigned char)(i * 53 + i / 241);
    const int same[][2] = { { 4, 0 }, { 5, 1 }, { 6, 2 }, { 7, 3 }, { -1, 3 }, { -2, 2 }, { -3, 1 } };
    for (int k = 0; k < 7; k++) {
        memset(ay, 0, sizeof ay); memset(auv, 0, sizeof auv); memset(by, 0, sizeof by); memset(buv, 0, sizeof buv);
        rotateNv12(sy, suv, w, h, ss, same[k][0], ay, 40, auv, 40);
        rotateNv12(sy, suv, w, h, ss, same[k][1], by, 40, buv, 40);
        assert(!memcmp(ay, by, sizeof ay) && !memcmp(auv, buv, sizeof auv));
    }
    // Four quarter turns, each fed the last one's output, give the picture back (the strides change on the way).
    static unsigned char y1[40 * 40], uv1[40 * 40], y2[40 * 40], uv2[40 * 40];
    rotateNv12(sy, suv, w, h, ss, 1, y1, 40, uv1, 40);         // 18 x 34
    rotateNv12(y1, uv1, h, w, 40, 1, y2, 40, uv2, 40);         // 34 x 18
    rotateNv12(y2, uv2, w, h, 40, 1, y1, 40, uv1, 40);         // 18 x 34
    rotateNv12(y1, uv1, h, w, 40, 1, y2, 40, uv2, 40);         // 34 x 18
    for (int r = 0; r < h; r++)
        assert(!memcmp(y2 + r * 40, sy + r * ss, w));
    for (int r = 0; r < h / 2; r++)
        assert(!memcmp(uv2 + r * 40, suv + r * ss, w));
    // Two half turns are the picture again too.
    rotateNv12(sy, suv, w, h, ss, 2, y1, 40, uv1, 40);
    rotateNv12(y1, uv1, w, h, 40, 2, y2, 40, uv2, 40);
    for (int r = 0; r < h; r++)
        assert(!memcmp(y2 + r * 40, sy + r * ss, w));
    // The smallest NV12 picture: 2 x 2, one chroma pair.
    const unsigned char tiny[4] = { 1, 2, 3, 4 }, tuv[2] = { 9, 8 };
    unsigned char oy[4], ouv[2];
    rotateNv12(tiny, tuv, 2, 2, 2, 1, oy, 2, ouv, 2);
    assert(oy[0] == 3 && oy[1] == 1 && oy[2] == 4 && oy[3] == 2 && ouv[0] == 9 && ouv[1] == 8);
    rotateNv12(tiny, tuv, 2, 2, 2, 2, oy, 2, ouv, 2);
    assert(oy[0] == 4 && oy[1] == 3 && oy[2] == 2 && oy[3] == 1 && ouv[0] == 9 && ouv[1] == 8);
    // Not written past the destination's rows when it is wider than the picture.
    unsigned char wide[4 * 8];
    memset(wide, 0x55, sizeof wide);
    rotateNv12(tiny, tuv, 2, 2, 2, 0, wide, 8, ouv, 2);
    assert(wide[0] == 1 && wide[1] == 2 && wide[2] == 0x55 && wide[8] == 3 && wide[9] == 4 && wide[10] == 0x55);

    // centreCrop: the view's aspect, even sides and offsets.
    crop(640, 480, 100, 100, 80, 0, 480, 480);
    crop(640, 480, 640, 480, 0, 0, 640, 480);          // the same aspect: all of it
    crop(640, 480, 320, 240, 0, 0, 640, 480);
    crop(640, 480, 1, 2, 200, 0, 240, 480);
    crop(640, 480, 0, 0, 0, 0, 640, 480);              // no view yet
    crop(640, 480, -1, 5, 0, 0, 640, 480);             // a negative side counts as none
    crop(640, 480, 5, -1, 0, 0, 640, 480);
    crop(641, 481, 100, 100, 80, 0, 480, 481);         // odd picture sides: the crop's other side stays odd
    crop(480, 640, 16, 9, 0, 184, 480, 270);
    crop(100, 100, 3, 1, 0, 34, 100, 32);
    crop(1920, 1080, 1080, 1920, 656, 0, 606, 1080);
    crop(2, 2, 1, 1000, 0, 0, 0, 2);                   // apparent edge: an extreme view crops to a width of 0
    crop(0, 0, 10, 10, 0, 0, 0, 0);
    puts("rotate_edge_test: ok");
    return 0;
}
