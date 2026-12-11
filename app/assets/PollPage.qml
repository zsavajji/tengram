import bb.cascades 1.4
import bb.system 1.2

// Create poll: the question, the options (two to start, up to 12) and whether several can be picked, or a quiz with its correct option
// ticked (one answer then). The engine checks Telegram's limits (poll.create); a failure toasts on the chat page, which this page has gone back to.
Page {
    id: page
    property string jid
    property int topic: 0
    // The message it replies to ("" none): a bot's reply keyboard asks for the poll.
    property string quote
    // A bot's poll button: "quiz" asks a quiz (the switch on and fixed), "regular" a plain poll (no switch); "" lets the user choose.
    property string quizMode
    property bool quiz: quizMode == "quiz" || (quizMode == "" && quizToggle.checked)
    // poll.create went out: its request id (the reply comes to the chat page's controller).
    signal sent(string request)
    titleBar: PageBar {
        title: qsTr("Create poll")
    }
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill // filled from the start: content-wide, it opened narrow and grew
            Container {
                topPadding: ui.du(2)
                bottomPadding: ui.du(2)
                leftPadding: ui.du(2)
                rightPadding: ui.du(2)
                horizontalAlignment: HorizontalAlignment.Fill
                Label {
                    text: qsTr("Question")
                }
                TextField {
                    id: question
                    hintText: qsTr("Ask something")
                    input.submitKey: SubmitKey.Next
                    input.submitKeyFocusBehavior: SubmitKeyFocusBehavior.Next
                }
                Label {
                    text: qsTr("Options")
                    topMargin: ui.du(2)
                }
                Container {
                    id: options
                    horizontalAlignment: HorizontalAlignment.Fill
                }
                Button {
                    id: addButton
                    text: qsTr("Add option")
                    topMargin: ui.du(1)
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: page.addOption().requestFocus()
                }
                Container {
                    topMargin: ui.du(2)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Label {
                        text: qsTr("Allow several answers")
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                    }
                    ToggleButton {
                        id: several
                        verticalAlignment: VerticalAlignment.Center
                        enabled: !page.quiz
                    }
                }
                Container {
                    visible: page.quizMode != "regular"
                    topMargin: ui.du(2)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Label {
                        text: qsTr("Quiz")
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                    }
                    ToggleButton {
                        id: quizToggle
                        verticalAlignment: VerticalAlignment.Center
                        checked: page.quizMode == "quiz"
                        enabled: page.quizMode == ""
                        onCheckedChanged: {
                            if (checked) {
                                several.checked = false
                            }
                        }
                    }
                }
                Label {
                    visible: page.quiz
                    multiline: true
                    text: qsTr("Tick the correct answer")
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
            }
        }
    }
    actions: [
        ActionItem {
            title: qsTr("Send")
            imageSource: "file:///usr/share/icons/bb_action_sendtextmessage.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: page.send()
        }
    ]
    attachedObjects: [
        // An option: its field and, in a quiz, the box that marks it correct (one at a time).
        ComponentDefinition {
            id: optionDef
            Container {
                id: option
                property alias field: optionField
                property alias correct: correctBox.checked
                property int number
                topMargin: ui.du(1)
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                TextField {
                    id: optionField
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    verticalAlignment: VerticalAlignment.Center
                    input.submitKey: SubmitKey.Next
                    input.submitKeyFocusBehavior: SubmitKeyFocusBehavior.Next
                }
                CheckBox {
                    id: correctBox
                    visible: page.quiz
                    verticalAlignment: VerticalAlignment.Center
                    leftMargin: ui.du(1)
                    onCheckedChanged: {
                        if (checked) {
                            page.markCorrect(option.number)
                        }
                    }
                }
            }
        },
        SystemToast {
            id: noAnswer
            body: qsTr("Tick the correct answer")
        },
        SystemToast {
            id: tooFew
            body: qsTr("A poll needs a question and two options")
        },
        SystemToast {
            id: offline
            body: qsTr("Not sent: Tengram is reconnecting. Try again in a moment.")
        }
    ]
    onCreationCompleted: {
        addOption()
        addOption()
    }
    // Called after the push, so the Q10's keyboard types into the question at once.
    function focusQuestion() {
        question.requestFocus()
    }
    // A new option field, up to 12. Returns the field, so Add option can focus it.
    function addOption() {
        var o = optionDef.createObject()
        o.number = options.count()
        o.field.hintText = qsTr("Option %1").arg(options.count() + 1)
        options.add(o)
        addButton.enabled = options.count() < 12
        return o.field
    }
    function markCorrect(number) {
        for (var i = 0; i < options.count(); i++) {
            if (i != number) {
                options.at(i).correct = false
            }
        }
    }
    function send() {
        var list = []
        var correct = -1 // its number among the options sent (blank ones are left out)
        for (var i = 0; i < options.count(); i++) {
            var t = options.at(i).field.text.trim()
            if (t != "") {
                if (options.at(i).correct) {
                    correct = list.length
                }
                list.push(t)
            }
        }
        if (question.text.trim() == "" || list.length < 2) {
            tooFew.show()
            return
        }
        if (page.quiz && correct < 0) {
            noAnswer.show()
            return
        }
        var args = {"chat": page.jid, "question": question.text.trim(), "options": list, "multiple": !page.quiz && several.checked}
        if (page.quiz) {
            args.quiz = correct
        }
        if (page.topic) {
            args.topic = page.topic
        }
        if (page.quote != "") {
            args.quote = page.quote
        }
        var request = engine.request("poll.create", args)
        if (!request) {
            offline.show()
            return
        }
        page.sent(request)
        nav.pop()
    }
}
