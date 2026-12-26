// MemoryPatch where there is no root helper: the constructor's state and the refusals. The install itself needs the
// phone.
// uses: MemoryPatch.cpp
// moc: MemoryPatch.h
#include "MemoryPatch.h"

#include <QCoreApplication>

#include <assert.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    MemoryPatch patch;
    assert(!patch.rootAvailable());
    assert(!patch.busy());
    assert(!patch.installed());                       // no /var/addons/headless-mem here
    assert(!patch.cameraOffered());                   // no Qualcomm chip here
    assert(patch.headline().startsWith("Root is not available"));
    assert(patch.headline().contains("/var/rootdata/use.root"));

    int changed = 0, finished = 0;
    bool ok = true;
    QObject::connect(&patch, &MemoryPatch::changed, [&]() { ++changed; });
    QObject::connect(&patch, &MemoryPatch::finished, [&](bool r) { ++finished; ok = r; });

    // install without root: fails at once with the constructor's text, still not busy.
    const QString text = patch.headline();
    patch.install();
    assert(changed == 1 && finished == 1 && !ok);
    assert(!patch.busy() && patch.headline() == text);
    patch.installCamera();
    assert(changed == 2 && finished == 2 && !ok);
    assert(patch.rowsOffered());                      // no /var/addons/contact-rows here
    patch.installRows();
    assert(changed == 3 && finished == 3 && !ok);

    // closeAll without root does nothing: no signal, no process.
    patch.closeAll();
    assert(changed == 3 && finished == 3 && !patch.busy());
    puts("memorypatch_test: ok");
    return 0;
}
