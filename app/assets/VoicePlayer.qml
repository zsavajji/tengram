import bb.cascades 1.4
import bb.multimedia 1.4

// The chat page's one voice-note player. Starting a note stops the one playing; the page's destruction ends it. The bubbles read playingId, loadingId, paused, posMs and durMs through the page's list.
// While a note plays the proximity sensor is held, and at the ear the note moves to the handset.
MediaPlayer {
    id: player
    property string jid
    property string playingId: ""
    property string loadingId: ""
    // The voice.play request in flight: a later tap replaces it, and its reply is dropped.
    property string req: ""
    // Where a seek on a note not yet playing goes, once its file is ready (ready()): the tap starts it there.
    property int pendingMs: 0
    property bool paused: mediaState == MediaState.Paused
    property int posMs: Number(position) || 0
    property int durMs: Number(duration) || 0
    property bool held: playingId != "" && !paused
    // The handle may change while playing; 0 is the default output.
    property bool atEar: held && proximity.near && settings.earSensor // off in Settings for a sensor that misreads
    // The sensor is held while a note plays and, after it ends, as long as the phone stays at the ear: releasing at once brought the screen back under the cheek.
    property bool watching: false
    property bool near: proximity.near
    function watch() {
        var want = held || (watching && proximity.near)
        if (want != watching) {
            watching = want
            want ? proximity.acquire(player) : proximity.release(player)
        }
    }
    onHeldChanged: watch()
    onNearChanged: watch()
    property bool covered: watching && proximity.near && settings.earSensor
    // Screen Input Guard switches the display and touchscreen off at the ear; the page's black cover stops only touches inside the page.
    property bool guarded: watching && settings.earSensor
    onGuardedChanged: proximity.guard(player, guarded)
    onAtEarChanged: {
        audioManagerHandle = atEar ? proximity.earHandle() : 0
        if (!atEar)
            proximity.dropEar()
        console.log("voice: at the ear " + atEar + ", audio handle " + audioManagerHandle)
    }
    // Anything but a failed download, which the bubble shows as retry.
    signal failed
    signal offline
    statusInterval: 100
    onPlaybackCompleted: {
        stop()
        playingId = ""
    }

    function toggle(id) {
        if (playingId == id) {
            if (paused) {
                play()
            } else {
                pause()
            }
            return
        }
        stop()
        playingId = ""
        pendingMs = 0 // a seek waiting on another note is not this one's
        req = engine.request("voice.play", { "chat": jid, "id": id })
        if (req == "") {
            offline()
            return
        }
        loadingId = id
    }
    // A touch on a bubble's waveform: the note playing or paused moves there; another starts there. pendingMs holds the point only while that request is in flight.
    function seek(id, ms) {
        if (playingId == id) {
            seekTime(ms)
            return
        }
        toggle(id)
        pendingMs = loadingId == id ? ms : 0
    }
    // ChatController's voiceReady: the WAV of the request in flight.
    function ready(id, path) {
        if (id != req || loadingId == "") {
            return
        }
        req = ""
        sourceUrl = "file://" + path
        playingId = loadingId
        loadingId = ""
        var at = pendingMs
        pendingMs = 0
        if (play() != MediaError.None) {
            playingId = ""
            failed()
        } else if (at > 0) {
            seekTime(at)
        }
    }
    // voice.play failed. Every page with a player hears of it: only the one whose request is in flight takes it.
    function fail(code) {
        if (req == "") {
            return
        }
        loadingId = ""
        req = ""
        pendingMs = 0
        if (code != "download_failed") {
            failed()
        }
    }
}
