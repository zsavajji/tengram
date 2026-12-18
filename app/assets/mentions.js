// The "@" picker's index (MentionBar.qml), one per bar (no .pragma library): members and recent inline bots as plain JS arrays,
// built once when they change. A QML variant array is converted again at every read, which a long group paid on every key.

var members = [] // {jid, name, user, low: the username in lower case, keys: the name's words and the username, lower case}
var bots = []    // {name, title, low}
var shownKey = null // the query the bar's rows answer, null for none
var shownRows = ""  // what those rows are, to leave equal rows alone

function setPeople(people) {
    var list = []
    for (var i = 0; people && i < people.length; i++) {
        var p = people[i]
        if (p.me || !p.name) {
            continue
        }
        var user = String(p.user || "")
        var keys = String(p.name).toLowerCase().split(" ")
        if (user != "") {
            keys.push(user.toLowerCase())
        }
        list.push({"jid": p.jid, "name": p.name, "user": user, "low": user.toLowerCase(), "keys": keys})
    }
    members = list
    shownKey = null
}

function setBots(list) {
    var out = []
    for (var i = 0; list && i < list.length; i++) {
        var u = String(list[i].name || "")
        if (u != "") {
            out.push({"name": u, "title": list[i].title || "", "low": u.toLowerCase()})
        }
    }
    bots = out
    shownKey = null
}

// Rows {jid, name, user, bot} for "@" + start (lower case). whole: the text is that alone, so the recent inline bots whose username
// starts with it come first (a member of the same username is left out); then the members with a word of the name, or the username,
// starting with it; all for "". A username is listed once.
function rows(start, whole) {
    var out = []
    var listed = {}
    if (whole) {
        for (var j = 0; j < bots.length; j++) {
            if (bots[j].low.indexOf(start) == 0) {
                listed[bots[j].low] = true
                out.push({"jid": "", "name": bots[j].title, "user": bots[j].name, "bot": true})
            }
        }
    }
    for (var i = 0; i < members.length; i++) {
        var p = members[i]
        if (p.low != "" && listed[p.low]) {
            continue
        }
        var keys = p.keys
        for (var k = 0; k < keys.length; k++) {
            if (start == "" || (keys[k] != "" && keys[k].indexOf(start) == 0)) {
                if (p.low != "") {
                    listed[p.low] = true
                }
                out.push({"jid": p.jid, "name": p.name, "user": p.user, "bot": false})
                break
            }
        }
    }
    return out
}

function signature(list) {
    var s = ""
    for (var i = 0; i < list.length; i++) {
        s += list[i].jid + "@" + list[i].user + "\n"
    }
    return s
}
