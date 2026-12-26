#include "settings/MemoryPatch.h"

#include <QDir>
#include <QFile>
#include <QProcessEnvironment>
#include <QStringList>

#include <fcntl.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

static const char *kResultFile = "/accounts/1000/shared/documents/tengram-memory-patch.txt";
static const char *kMemoryStart = "/var/addons/headless-mem/init/start.sh";
static const char *kCameraStart = "/var/addons/camera-log/init/start.sh";
static const char *kRowsStart = "/var/addons/contact-rows/init/start.sh";
static const char *kMarker = "Installation completed successfully.";

MemoryPatch::MemoryPatch(QObject *parent)
    : QObject(parent), m_addon(Memory), m_busy(false)
{
    look();
    // AutoRoot v4 ships __root; older setups have only u_root.
    if (QFile::exists("/base/bin/__root"))
        m_helper = "/base/bin/__root";
    else if (QFile::exists("/base/bin/u_root"))
        m_helper = "/base/bin/u_root";
    else
        m_headline = tr("Root is not available: Tengram needs AutoRoot v4 with root enabled (/var/rootdata/use.root).");

    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, SIGNAL(finished(int,QProcess::ExitStatus)),
            this, SLOT(processFinished(int,QProcess::ExitStatus)));
    connect(&m_process, SIGNAL(error(QProcess::ProcessError)),
            this, SLOT(processError(QProcess::ProcessError)));
}

void MemoryPatch::look()
{
    // "MSM8960_…" on the Classic, "MSM8974AA_…" on the Passport: camera-log knows the camera libraries of both, the only two in the
    // system image. The first Z10 has no Qualcomm chip.
    utsname u;
    const bool known = uname(&u) >= 0 && strncmp(u.machine, "MSM", 3) == 0;
    m_installed = QFile::exists(kMemoryStart);
    m_cameraOffered = known && !QFile::exists(kCameraStart);
}

bool MemoryPatch::rowsOffered() const
{
    return !QFile::exists(kRowsStart);
}

void MemoryPatch::fail(const QString &headline)
{
    m_headline = headline;
    emit changed();
    emit finished(false);
}

void MemoryPatch::install() { installAddon(Memory); }
void MemoryPatch::installCamera() { installAddon(Camera); }
void MemoryPatch::installRows() { installAddon(Rows); }

void MemoryPatch::installAddon(Addon addon)
{
    if (m_busy)
        return;
    if (m_helper.isEmpty()) {
        fail(m_headline);
        return;
    }
    const QString name = addon == Camera ? "camera-log.zip" : addon == Rows ? "contact-rows.zip" : "headless-mem.zip";
    const QString zip = QDir::currentPath() + "/app/native/" + name;
    if (!QFile::exists(zip)) {
        fail(tr("The addon %1 is missing from this app.").arg(name));
        return;
    }
    m_addon = addon;
    /* The installer starts the addon's start.sh in the background and returns before the patch is on: the run ends when a new line
       of the addon's ([HMEM], [CAMLOG], [CONTACTROWS]) is in installer.log, or after 20 s. The engine is not ended here: the navigator keeps an app's
       capabilities until every process of the app has ended, this UI included. closeAll() ends both. */
    runRoot(QString("L=/var/log/installer.log; n0=$(grep -c %1 $L 2>/dev/null); "
            "/var/rootdata/installer \"$TG_ZIP\" </dev/null; "
            "i=0; while [ $i -lt 20 ] && [ \"$(grep -c %1 $L 2>/dev/null)\" = \"${n0:-0}\" ]; do sleep 1; i=$((i+1)); done; "
            "grep %1 $L 2>/dev/null; true").arg(addon == Camera ? "CAMLOG" : addon == Rows ? "CONTACTROWS" : "HMEM"),
            zip);
}

/* Ends the engine, then this UI, from commands with their own app id: once no process of the app is left, the navigator
   rereads the patched limit at the next launch. The 1 s lets this call return first. */
void MemoryPatch::closeAll()
{
    if (m_busy || m_helper.isEmpty())
        return;
    runRoot("sleep 1; slay -f tengramd 2>/dev/null; slay -f tengram 2>/dev/null; true", QString());
}

void MemoryPatch::runRoot(const QString &commands, const QString &zip)
{
    const QString patcher = QDir::currentPath() + "/app/native/tg-install-patcher";
    if (!QFile::exists(patcher)) {
        fail(tr("The helper tg-install-patcher is missing from this app."));
        return;
    }

    /* Only what the commands need: the app's own environment (relative LD_LIBRARY_PATH, sandbox HOME, TMPDIR) must not
       leak into a root shell. The zip path and commands travel in environment variables, never in the command text, so no
       quoting is needed. */
    QProcessEnvironment env;
    env.insert("PATH", "/proc/boot:/bin:/usr/bin:/sbin:/usr/sbin:/base/bin");
    env.insert("HOME", "/root");
    env.insert("TG_ZIP", zip);
    env.insert("TG_CMD", commands);
    /* On BB10 the system ends every process carrying an app's id when the app exits, and children inherit it, so the
       commands start through tg-install-patcher, which gives them a new id and session. Output goes to a file; the root
       shell waits for the .done file and prints it. */
    env.insert("TG_PATCHER", patcher);
    m_process.setProcessEnvironment(env);

    m_headline.clear();
    /* Busy before start(): a start that fails at once reports inside start() itself, which must find the run in progress. */
    m_busy = true;
    emit changed();

    /* Cascades leaves its navigator, GPU, screen, input and PPS connections open across exec; the root shell and the
       installer's processes would inherit them, and the system ends every process holding them when the app exits. */
    for (long fd = 3, max = sysconf(_SC_OPEN_MAX); fd < max; ++fd)
        fcntl((int)fd, F_SETFD, FD_CLOEXEC);

    m_process.start(m_helper, QStringList());
    if (!m_busy)
        return;
    /* Closing the channel gives the root shell its EOF once the commands are through. */
    m_process.write(
        "cd /\n"
        "export TG_OUT=/var/tmp/tg-patch.$$\n"
        "H=/var/tmp/tg-install-patcher.$$\n"
        "cp \"$TG_PATCHER\" \"$H\" && chmod 755 \"$H\" && /proc/boot/pathtrust \"!$H\" >/dev/null 2>&1\n"
        "if ! \"$H\" sh -c 'sh -c \"$TG_CMD\" </dev/null >\"$TG_OUT\" 2>&1; "
        "mv \"$TG_OUT\" \"$TG_OUT.done\"' </dev/null >/dev/null 2>&1; then\n"
        "echo \"Could not start the commands as a new application (tg-install-patcher).\"\n"
        "rm -f \"$H\"\n"
        "exit\n"
        "fi\n"
        "rm -f \"$H\"\n"
        "while [ ! -f \"$TG_OUT.done\" ]; do sleep 1; done\n"
        "cat \"$TG_OUT.done\"\n"
        "rm -f \"$TG_OUT.done\"\n");
    m_process.closeWriteChannel();
}

void MemoryPatch::processFinished(int exitCode, QProcess::ExitStatus status)
{
    Q_UNUSED(exitCode);
    Q_UNUSED(status);
    if (!m_busy)
        return;

    /* The helper always exits 0: only the output tells success from failure. */
    const QByteArray data = m_process.readAll();
    const QString text = QString::fromUtf8(data);
    const bool ok = text.contains(kMarker);

    // The whole output, readable in Documents.
    QFile file(kResultFile);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(data);
    file.close();

    if (text.trimmed().isEmpty())
        m_headline = tr("The root helper gave no output. Is root enabled in AutoRoot (/var/rootdata/use.root)?");
    else if (ok && m_addon == Rows)
        m_headline = tr("Installed. Tengram is now on your contacts' pages in Contacts.");
    else if (ok && m_addon == Camera)
        m_headline = tr("Installed. The camera patch is on, and comes back on each time the phone starts.");
    else if (ok)
        m_headline = tr("Installed. Tengram has to close once to use the new memory limit: open it again afterwards.");
    else
        m_headline = tr("The install did not finish. The output is in Documents, tengram-memory-patch.txt.");

    look();
    m_busy = false;
    emit changed();
    emit finished(ok);
}

/* After any other error finished() still follows. */
void MemoryPatch::processError(QProcess::ProcessError error)
{
    if (error != QProcess::FailedToStart || !m_busy)
        return;
    m_busy = false;
    fail(tr("Could not start the root helper %1.").arg(m_helper));
}
