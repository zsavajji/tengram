// Polls::fill: run with tests/ui/run.sh
// uses: Polls.cpp
#include "Polls.h"

#include <assert.h>
#include <stdio.h>

static QString U(const char *s) { return QString::fromUtf8(s); }

static QVariantMap option(QVariantMap data, int i)
{
    return data["options"].toList().value(i).toMap();
}

int main()
{
    // A full extra.
    QVariantMap extra;
    extra["options"] = QVariantList() << U("Yes") << U("No") << U("Maybe");
    extra["votes"] = QVariantList() << 2 << 0 << 5;
    extra["mine"] = QVariantList() << 2;
    extra["voted"] = 7;
    extra["closed"] = true;
    extra["fixed"] = true;
    extra["max"] = 1;
    QVariantMap data;
    Polls::fill(extra, data);
    assert(data["votesText"].toString() == U("Yes (2)\nNo (0)\nMaybe (5)"));
    assert(data["max"].toInt() == 1);
    assert(data["mine"].toList() == (QVariantList() << 2));
    assert(data["voted"].toInt() == 7);
    assert(data["pollClosed"].toBool() && data["pollFixed"].toBool());
    assert(data["options"].toList().size() == 3);
    assert(option(data, 0)["name"].toString() == U("Yes") && option(data, 0)["count"].toInt() == 2);
    assert(option(data, 2)["name"].toString() == U("Maybe") && option(data, 2)["count"].toInt() == 5);
    assert(option(data, 1)["voters"].isValid() && option(data, 1)["voters"].toString().isEmpty()); // anonymous
    assert(option(data, 0).size() == 3);
    assert(data.size() == 7);

    // An empty extra: every key is set, none undefined.
    data.clear();
    Polls::fill(QVariantMap(), data);
    assert(data.size() == 7);
    assert(data["votesText"].toString().isEmpty() && data["votesText"].isValid());
    assert(data["max"].toInt() == 0 && data["voted"].toInt() == 0);
    assert(data["mine"].toList().isEmpty() && data["options"].toList().isEmpty());
    assert(!data["pollClosed"].toBool() && !data["pollFixed"].toBool());
    assert(data["pollClosed"].type() == QVariant::Bool && data["mine"].type() == QVariant::List);

    // An old row without votes counts 0 for each option.
    extra.clear();
    extra["options"] = QVariantList() << U("A") << U("B");
    data.clear();
    Polls::fill(extra, data);
    assert(data["votesText"].toString() == U("A (0)\nB (0)"));
    assert(option(data, 1)["count"].toInt() == 0);

    // Votes shorter than options: the rest count 0; longer than options: the extra ones are ignored.
    extra["votes"] = QVariantList() << 4;
    data.clear();
    Polls::fill(extra, data);
    assert(data["votesText"].toString() == U("A (4)\nB (0)"));
    extra["votes"] = QVariantList() << 1 << 2 << 3 << 4;
    data.clear();
    Polls::fill(extra, data);
    assert(data["options"].toList().size() == 2 && data["votesText"].toString() == U("A (1)\nB (2)"));

    // A single option has no newline; names are not escaped; a non-string name goes through toString.
    extra.clear();
    extra["options"] = QVariantList() << U("a < b (1)");
    data.clear();
    Polls::fill(extra, data);
    assert(data["votesText"].toString() == U("a < b (1) (0)"));
    extra["options"] = QVariantList() << 42;
    data.clear();
    Polls::fill(extra, data);
    assert(option(data, 0)["name"].toString() == U("42"));

    // max, voted and a multiple-choice poll; closed and fixed read as booleans.
    extra.clear();
    extra["max"] = 0;
    extra["mine"] = QVariantList() << 0 << 2;
    extra["closed"] = 1;
    data.clear();
    Polls::fill(extra, data);
    assert(data["max"].toInt() == 0 && data["mine"].toList().size() == 2);
    assert(data["pollClosed"].toBool() && !data["pollFixed"].toBool());

    // Keys already in data stay unless set here; the ones set here are replaced.
    data.clear();
    data["keep"] = 1;
    data["voted"] = 99;
    Polls::fill(extra, data);
    assert(data["keep"].toInt() == 1 && data["voted"].toInt() == 0);

    // A damaged extra (the wrong types) reads as empty.
    extra.clear();
    extra["options"] = U("not a list");
    extra["votes"] = 5;
    extra["mine"] = U("x");
    data.clear();
    Polls::fill(extra, data);
    assert(data["options"].toList().isEmpty() && data["mine"].toList().isEmpty());
    puts("polls_test: ok");
    return 0;
}
