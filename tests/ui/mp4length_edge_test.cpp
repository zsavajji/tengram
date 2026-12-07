// Mp4Length edge cases (64-bit and open-ended boxes, unknown lengths, truncated headers, rounding): run with tests/ui/run.sh
#include "Mp4Length.h"

#include <assert.h>
#include <stdio.h>
#include <string>

static std::string num(unsigned long long v, int n)
{
    std::string s;
    for (int i = n - 1; i >= 0; --i)
        s += (char)(v >> (8 * i));
    return s;
}

static std::string box(const char *type, const std::string &body) { return num(body.size() + 8, 4) + type + body; }

// A box whose size is the 64-bit one that follows its type.
static std::string wide(const char *type, const std::string &body) { return num(1, 4) + type + num(body.size() + 16, 8) + body; }

// A box with size 0: it runs to the end of the file.
static std::string open(const char *type, const std::string &body) { return num(0, 4) + type + body; }

static const std::string rest(80, '\0');
static std::string mvhd0(unsigned long long scale, unsigned long long len) { return box("mvhd", num(0, 4 + 8) + num(scale, 4) + num(len, 4) + rest); }
static std::string mvhd1(unsigned long long scale, unsigned long long len) { return box("mvhd", num(1 << 24, 4) + num(0, 16) + num(scale, 4) + num(len, 8) + rest); }
static std::string mehd0(unsigned long long len) { return box("mehd", num(0, 4) + num(len, 4)); }
static std::string mehd1(unsigned long long len) { return box("mehd", num(1 << 24, 4) + num(len, 8)); }
static const std::string trex = box("trex", std::string(24, '\0'));

static Mp4Length::Info info(const std::string &bytes)
{
    const char *path = "/tmp/mp4length_edge_test.mp4";
    FILE *f = fopen(path, "wb");
    assert(f);
    const size_t n = fwrite(bytes.data(), 1, bytes.size(), f);
    assert(n == bytes.size());
    fclose(f);
    const Mp4Length::Info r = Mp4Length::info(path);
    remove(path);
    return r;
}
static long long ms(const std::string &bytes) { return info(bytes).ms; }

int main()
{
    // be(): big-endian of n bytes.
    const unsigned char b[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    assert(Mp4Length::be(b, 0) == 0 && Mp4Length::be(b, 1) == 1 && Mp4Length::be(b, 4) == 0x01020304ULL);
    assert(Mp4Length::be(b, 8) == 0x0102030405060708ULL);
    const unsigned char ff[8] = { 255, 255, 255, 255, 255, 255, 255, 255 };
    assert(Mp4Length::be(ff, 8) == ~0ULL);

    // mvhd: milliseconds from the timescale, rounded down; version 0 and 1.
    assert(ms(mvhd0(1000, 3600000)) == 3600000);       // an mvhd outside a moov counts too
    assert(ms(box("moov", mvhd0(1000, 61234))) == 61234);
    assert(ms(box("moov", mvhd0(3, 1))) == 333);
    assert(ms(box("moov", mvhd0(90000, 90000 * 7200LL))) == 7200000);
    assert(ms(box("moov", mvhd1(600, 6300))) == 10500);
    assert(ms(box("moov", mvhd1(1000, 5000000000ULL))) == 5000000000LL); // 64-bit length
    assert(ms(box("moov", mvhd0(1000, 0))) == 0);
    assert(ms(box("moov", mvhd0(0, 5000))) == 0);       // no timescale
    assert(ms(box("moov", mvhd0(1000, 0xFFFFFFFFULL))) == 0);     // all ones is unknown
    assert(ms(box("moov", mvhd1(1000, ~0ULL))) == 0);
    assert(ms(box("moov", mvhd1(1000, 0xFFFFFFFFULL))) == 4294967295LL); // all ones only in version 0's width counts in version 0
    // A moov with no mvhd, an empty moov, an empty file, a few bytes.
    assert(ms(box("moov", std::string(40, 'x'))) == 0);
    assert(ms(box("moov", "")) == 0);
    assert(ms("") == 0);
    assert(ms("abc") == 0);
    assert(ms(num(8, 4) + "ftyp") == 0);

    // Box sizes: 64-bit, to the end of the file, too small, past the file.
    assert(ms(wide("moov", mvhd0(1000, 2000))) == 2000);
    assert(ms(box("free", "xx") + open("moov", mvhd0(1000, 2000))) == 2000);
    assert(ms(open("mdat", std::string(100, 'm'))) == 0);
    assert(ms(num(4, 4) + "free" + box("moov", mvhd0(1000, 2000))) == 0);   // size < header stops the walk
    assert(ms(num(0xFFFFFFF0u, 4) + "free" + box("moov", mvhd0(1000, 2000))) == 0);
    assert(ms(box("moov", mvhd0(1000, 2000)) + num(4000, 4) + "mdat") == 2000); // the broken box after it is never reached
    assert(ms(num(1, 4) + "moov" + num(5, 8) + mvhd0(1000, 2000)) == 0);   // a 64-bit size below its own header
    assert(ms(num(1, 4) + "moov" + std::string(3, '\0')) == 0);             // 64-bit size cut short
    // Boxes are skipped by size, in any order, and a nested moov in an unknown box is not entered.
    assert(ms(box("ftyp", "mp41....") + box("free", std::string(500, 'f')) + box("mdat", std::string(2000, 'm'))
              + box("moov", box("udta", std::string(10, 'u')) + mvhd0(1000, 7777))) == 7777);
    assert(ms(box("udta", box("moov", mvhd0(1000, 7777)))) == 0);
    // A truncated mvhd (body under 32 bytes) is ignored.
    assert(ms(box("moov", box("mvhd", std::string(31, '\0')))) == 0);
    assert(ms(box("moov", box("mvhd", num(0, 12) + num(1000, 4) + num(2000, 4) + std::string(12, 0)))) == 2000); // exactly 32
    // The file cut inside the mvhd's body: the length is lost.
    std::string cut = box("moov", mvhd0(1000, 2000));
    assert(ms(cut.substr(0, cut.size() - 60)) == 0);

    // Fragmented: mehd gives the length when mvhd's is 0, version 0 and 1; mvhd's wins when it has one.
    Mp4Length::Info i = info(box("moov", mvhd0(1000, 0) + box("mvex", mehd0(9000) + trex)));
    assert(i.ms == 9000 && i.fragmented);
    i = info(box("moov", mvhd1(1000, 0) + box("mvex", mehd1(12345678901ULL) + trex)));
    assert(i.ms == 12345678901LL && i.fragmented);
    i = info(box("moov", mvhd0(1000, 0) + box("mvex", trex)));
    assert(i.ms == 0 && i.fragmented);                 // fragmented, no length
    i = info(box("moov", mvhd0(1000, 4000) + box("mvex", mehd0(9000) + trex)));
    assert(i.ms == 4000 && !i.fragmented);             // mvex but mvhd has the length: not "fragmented"
    i = info(box("moov", mvhd0(1000, 0xFFFFFFFFULL) + box("mvex", mehd0(9000))));
    assert(i.ms == 9000 && i.fragmented);              // an unknown mvhd length counts as 0
    i = info(box("moov", box("mvex", mehd0(9000)) + mvhd0(1000, 0)));
    assert(i.ms == 9000 && i.fragmented);              // mvex before mvhd
    i = info(box("moov", mvhd0(1000, 0) + box("mvex", box("mehd", num(0, 4) + std::string(3, '\0')))));
    assert(i.ms == 0 && i.fragmented);                 // a mehd too short is ignored
    i = info(box("moov", mvhd0(1000, 0) + box("mvex", box("mehd", num(1 << 24, 4) + num(0, 4)))));
    assert(i.ms == 0 && i.fragmented);                 // a version 1 mehd needs 12 bytes of body
    i = info(box("moov", mvhd0(0, 0) + box("mvex", mehd0(9000))));
    assert(i.ms == 0 && i.fragmented);                 // no timescale: no length
    i = info(box("mvex", mehd0(9000)) + box("moov", mvhd0(1000, 0)));
    assert(i.ms == 9000 && i.fragmented);              // an mvex outside a moov is read too
    i = info(box("moov", mvhd0(1000, 4000)));
    assert(i.ms == 4000 && !i.fragmented);
    i = info("");
    assert(i.ms == 0 && !i.fragmented);
    i = Mp4Length::info("/nonexistent/x.mp4");
    assert(i.ms == 0 && !i.fragmented);
    puts("mp4length_edge_test: ok");
    return 0;
}
