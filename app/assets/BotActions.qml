import bb.cascades 1.4
import bb.system 1.2

// A bot's side of the chat page: inline buttons (press, the answer: a toast, an alert, a link, a login, a copy, a person, a switch
// inline), a /command tapped in a message, the reply keyboard's buttons, and inline mode's question about our position. The
// requests go through the controller, whose replies come back as botAnswered and botFailed. An invisible Container in the page's
// hidden partSlot, as LiveActions: bb.system dialogs need a host.
Container {
    id: bots
    property variant chat
    property variant chatCtl
    property variant messages // the MessageList
    property variant inputArea // the ChatInput (not named input: `input: input` would read this property)
    visible: false
    // What a dialog or a picker waits on, assigned whole (a variant's object is copied at each read): an inline button waiting
    // for the password {id, row, col, text}, the press a login dialog confirms {press}, a reply keyboard's button {row, col, text,
    // quote} (its chat button's pick is shared with the bot), a switch inline's text {inline: "@bot query"} for the chat picked.
    property variant held: ({})
    property string url // the link the dialog asks about
    onCreationCompleted: {
        chatCtl.botAnswered.connect(bots.answer)
        chatCtl.botFailed.connect(bots.failed)
        chatCtl.inlineLocationWanted.connect(bots.askLocation)
        chatCtl.shareOptionsReady.connect(bots.chatsOffered)
    }
    function press(msg, row, col) {
        var b = msg.kb[row][col]
        if (b[1] == "pw") {
            held = {"id": msg.id, "row": row, "col": col, "text": b[0]}
            password.show()
            return
        }
        chatCtl.pressButton(msg.id, row, col, b[0], "")
    }
    // A /command tapped in a message; in a group one with no bot named gets the bot that sent the message (bot, extra.bot).
    // Not where we can't write (a channel's post, a chat that shows Start or Join).
    function command(text, bot) {
        if (inputArea.readOnly) {
            return
        }
        if (bot && text.indexOf("@") < 0) {
            text = text + "@" + bot
        }
        messages.followOwn = true
        if (!chatCtl.sendPlain(text, "")) {
            messages.followOwn = false
            notSent.show()
        }
    }
    function answer(a) {
        if (a.login) {
            held = {"press": a.press}
            loginDialog.title = qsTr("Log in to %1 as %2?").arg(a.login.domain).arg(engine.link.name || "")
            loginDialog.includeRememberMe = !!a.login.write
            loginDialog.rememberMeText = qsTr("Allow %1 to message me").arg(a.login.bot)
            loginDialog.rememberMeChecked = true
            loginDialog.show()
            return
        }
        if (a.copy) {
            chatCtl.copy(a.copy)
            toast.body = qsTranslate("ChatPage", "Copied")
            toast.show()
            return
        }
        if (a.person) {
            nav.showPerson(a.person, "")
            return
        }
        if (a.inline) {
            switchInline(a)
            return
        }
        // An alert with a link too would stack two dialogs: its text is a toast then.
        if (a.text && a.alert && !a.url) {
            alert.body = a.text
            alert.show()
        } else if (a.text) {
            toast.body = a.text
            toast.show()
        }
        if (a.url) {
            open(a.url, !!a.now)
        }
    }
    // A Telegram link opens in the app; any other is asked about first, unless the bot's answer says now.
    function open(link, now) {
        if (now || invites.isTelegramLink(link)) {
            invites.openUrl(link)
            return
        }
        url = link
        linkDialog.body = link
        linkDialog.show()
    }
    // "@bot query" in this chat's composer, in the chat the button names, or in one the user picks of the kinds it allows.
    function switchInline(a) {
        var text = "@" + a.inline.bot + " " + (a.inline.query || "")
        if (a.here) {
            inputArea.putText(text)
        } else if (a.chat) {
            inlineTo(a.chat, text, a.name, a.kind)
        } else {
            held = {"inline": text}
            var p = a.pick || {}
            var kinds = []
            if (p.users) {
                kinds.push("user")
            }
            if (p.bots) {
                kinds.push("bot")
            }
            if (p.groups) {
                kinds.push("group")
            }
            if (p.channels) {
                kinds.push("channel")
            }
            pickChat(kinds.length == 4 ? "" : kinds.join(","))
        }
    }
    // A chat not in the list opens as SearchPage opens one: a person or bot as a contact's Message does, a public group or channel
    // read-only with Join. name and kind come with a chat the button names; a picked chat is always in the list.
    function inlineTo(jid, text, name, kind) {
        if (jid == chat.jid) {
            inputArea.putText(text)
            return
        }
        var row = chats.chat(jid)
        if (!row.jid) {
            row = {"jid": jid, "kind": kind == "channel" ? 3 : kind == "group" ? 1 : 0, "bot": kind == "bot" ? 1 : 0,
                   "initials": "#", "color": "#087099", "name": name}
        }
        var opened = nav.openRow(row) // the app opens it over the list, the Hub card in this one's place
        if (opened.putText) {
            opened.putText(text)
        }
    }
    function pickChat(kinds, only) {
        var picker = pickerDef.createObject()
        picker.picking = true
        picker.kinds = kinds
        picker.only = only || []
        picker.picked.connect(bots.chatPicked)
        nav.push(picker)
        picker.focusSearch()
    }
    function chatPicked(c) {
        if (held.inline) {
            if (c.jid == chat.jid) {
                nav.pop() // back to this chat; any other opens over the list
            }
            inlineTo(c.jid, held.inline)
            return
        }
        chatCtl.shareWithBot(held.row, held.col, held.text, {"to": c.jid})
        nav.pop()
    }
    function failed(cmd, code) {
        if (code == "changed" || cmd == "bot.keyboard.done") {
            return // the bot drew a new keyboard: it is on its way
        }
        if (code == "no_engine") {
            notSent.show()
            return
        }
        if (cmd == "location.get") {
            toast.body = code == "location_off" ? qsTranslate("LocationPage", "Location Services are off. Turn them on to send where you are.")
                                                : qsTranslate("LocationPage", "Couldn't ask for your position. Try again in a moment.")
        } else if (cmd == "location.send") {
            toast.body = qsTranslate("ChatPage", "Couldn't send the location")
        } else if (code == "bad_password") {
            toast.body = qsTranslate("errors", "That password isn't right.")
        } else if (cmd == "bot.press" || cmd == "bot.login") {
            toast.body = qsTr("The bot didn't answer. Try again in a moment.")
        } else {
            toast.body = qsTr("Couldn't send this to the bot")
        }
        toast.show()
    }
    // A reply keyboard's button; arg: a poll's kind, the most users, a chat's kind. A one-time keyboard goes only once the action
    // went through (the controller's keyboardUsed and useKeyboardOn); a failure or a cancel keeps it.
    function key(row, col, text, kind, arg) {
        // Outside a chat with the bot the answer replies to the keyboard's message, so the bot knows it.
        var quote = chat.kind != 0 ? chatCtl.keyboard.id : ""
        held = {"row": row, "col": col, "text": text, "quote": quote}
        if (kind == "t") {
            messages.followOwn = true
            if (!chatCtl.sendPlain(text, quote)) {
                messages.followOwn = false
                notSent.show()
                return
            }
            chatCtl.keyboardUsed()
        } else if (kind == "ph") {
            var who = chatCtl.keyboardBot()
            phoneDialog.title = who != "" ? qsTr("Share your phone number with %1?").arg(who) : qsTr("Share your phone number?")
            phoneDialog.show()
        } else if (kind == "loc") {
            var to = chatCtl.keyboardBot()
            keyLocationDialog.title = to != "" ? qsTr("Share your location with %1?").arg(to) : qsTr("Share your location?")
            keyLocationDialog.show()
        } else if (kind == "poll") {
            var p = pollDef.createObject()
            p.jid = chat.jid
            p.topic = inputArea.topic
            p.quote = quote
            p.quizMode = arg
            p.sent.connect(bots.pollSent)
            nav.push(p)
            p.focusQuestion()
        } else if (kind == "users") {
            var u = peopleDef.createObject()
            u.limit = Math.max(1, parseInt(arg) || 1)
            var a = chatCtl.keyArgs(row, col, text)
            a.id = chatCtl.keyboard.id
            u.share = a
            u.load()
            u.picked.connect(bots.usersPicked)
            nav.push(u)
        } else if (kind == "chat") {
            // Only the chats the bot accepts: asked first, chatsOffered opens the picker.
            held = {"row": row, "col": col, "text": text, "quote": quote, "kinds": arg == "channel" ? "channel" : "group"}
            chatCtl.shareOptions(row, col, text)
        }
    }
    function chatsOffered(options) {
        if (!held.kinds) {
            return
        }
        var kinds = held.kinds
        var jids = options.chats || []
        if (jids.length == 0) {
            toast.body = qsTr("None of your chats fits what this bot asks for.")
            toast.show()
            return
        }
        pickChat(kinds, jids)
    }
    // poll.create went out: its reply ends a one-time keyboard.
    function pollSent(request) {
        chatCtl.useKeyboardOn(request)
    }
    function usersPicked(users) {
        chatCtl.shareWithBot(held.row, held.col, held.text, {"users": users})
    }
    function askLocation(bot) {
        inlineLocationDialog.title = qsTr("Share your location with %1?").arg("@" + bot)
        inlineLocationDialog.show()
    }
    attachedObjects: [
        SystemToast {
            id: toast
        },
        SystemToast {
            id: notSent
            body: qsTranslate("ChatPage", "Not sent: Tengram is reconnecting. Try again in a moment.")
        },
        SystemDialog {
            id: alert
            confirmButton.label: qsTranslate("TranslatePicker", "OK")
            cancelButton.label: ""
        },
        SystemDialog {
            id: linkDialog
            title: qsTr("Open this link?")
            confirmButton.label: qsTr("Open")
            cancelButton.label: qsTranslate("LiveActions", "Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    invites.openUrl(bots.url)
                }
            }
        },
        // rememberMeChecked is only the box's first state: the user's choice is rememberMeSelection().
        SystemDialog {
            id: loginDialog
            confirmButton.label: qsTr("Log in")
            cancelButton.label: qsTranslate("LiveActions", "Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    bots.chatCtl.login(bots.held.press, loginDialog.includeRememberMe && loginDialog.rememberMeSelection())
                }
            }
        },
        SystemPrompt {
            id: password
            title: qsTr("Your account's password")
            body: qsTr("The bot asks for your two-step verification password.")
            inputField.inputMode: SystemUiInputMode.Password
            cancelButton.label: qsTranslate("LiveActions", "Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection && inputFieldTextEntry() != "") {
                    bots.chatCtl.pressButton(bots.held.id, bots.held.row, bots.held.col, bots.held.text, inputFieldTextEntry())
                }
            }
        },
        SystemDialog {
            id: phoneDialog
            confirmButton.label: qsTranslate("PhotoViewer", "Share")
            cancelButton.label: qsTranslate("LiveActions", "Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    bots.messages.followOwn = true
                    bots.chatCtl.sharePhone(bots.held.row, bots.held.col, bots.held.text)
                }
            }
        },
        SystemDialog {
            id: keyLocationDialog
            confirmButton.label: qsTranslate("PhotoViewer", "Share")
            cancelButton.label: qsTranslate("LiveActions", "Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    bots.messages.followOwn = true
                    bots.chatCtl.sendLocation(bots.held.quote)
                }
            }
        },
        SystemDialog {
            id: inlineLocationDialog
            confirmButton.label: qsTranslate("PhotoViewer", "Share")
            cancelButton.label: qsTranslate("LiveActions", "Cancel")
            onFinished: bots.chatCtl.inlineLocation(value == SystemUiResult.ConfirmButtonSelection)
        },
        ComponentDefinition {
            id: pollDef
            source: "PollPage.qml"
        },
        ComponentDefinition {
            id: peopleDef
            source: "PickPeoplePage.qml"
        },
        ComponentDefinition {
            id: pickerDef
            source: "SharePage.qml"
        }
    ]
}
