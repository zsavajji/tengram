// sizes.h (sizeText): run with tests/ui/run.sh
#include "sizes.h"

#include <assert.h>
#include <stdio.h>

static QString U(const char *s) { return QString::fromUtf8(s); }

int main()
{
    const QLocale c = QLocale::c();
    const QLocale it(QLocale::Italian, QLocale::Italy);
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    // Unknown: 0 or less.
    assert(sizeText(0, c).isEmpty());
    assert(sizeText(-1, c).isEmpty());
    assert(sizeText(-5000000, c).isEmpty());
    // Whole KB under 1 MB, at least 1, rounded down.
    assert(sizeText(1, c) == U("1 KB"));
    assert(sizeText(1023, c) == U("1 KB"));
    assert(sizeText(1024, c) == U("1 KB"));
    assert(sizeText(2047, c) == U("1 KB"));
    assert(sizeText(2048, c) == U("2 KB"));
    assert(sizeText(1048575, c) == U("1023 KB"));               // the last byte under 1 MB
    assert(sizeText(1048575, it) == U("1023 KB"));              // KB take no locale
    // MB with one decimal in the locale's own separator.
    assert(sizeText(1048576, c) == U("1.0 MB"));
    assert(sizeText(1572864, c) == U("1.5 MB"));
    assert(sizeText(1100000, c) == U("1.0 MB"));                // 1.049 rounds down
    assert(sizeText(1600000, c) == U("1.5 MB"));                // 1.526 rounds to 1.5
    assert(sizeText(5 * 1048576LL, c) == U("5.0 MB"));
    assert(sizeText(1572864, it) == U("1,5 MB"));
    assert(sizeText(1572864, en) == U("1.5 MB"));
    // No unit past MB, and the locale groups thousands (not the C locale).
    assert(sizeText(1099511627776LL, c) == U("1048576.0 MB"));
    assert(sizeText(1099511627776LL, en) == U("1,048,576.0 MB"));
    assert(sizeText(1099511627776LL, it) == U("1.048.576,0 MB"));
    assert(sizeText(1049076000LL, en) == U("1,000.5 MB"));
    puts("sizes_test: ok");
    return 0;
}
