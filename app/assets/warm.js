.pragma library

// The QML files a chat page uses, in dependency order (leaves first, the page last): ChatsPage and the Hub card compile them one at a
// time, each on its own timer tick, so opening the first chat page of a run waits for none of them for long.
var parts = ["TapArea", "Composer", "MentionBar", "EmojiBar", "CommandBar", "InlineResults", "ReplyKeyboard", "Recorder",
    "RecordingBar", "ReplyBar", "RoundFill", "StagedBar", "TrackpadScroll", "ChatInput", "Tile", "ChatTitleBar", "EmptyNote",
    "InfoAction", "JumpButton", "LiveActions", "BotActions", "LiveBar", "LocationAction", "KeyboardScroll", "MessageList",
    "PinnedAction", "PollAction", "ReactBar", "RevokeDialog", "SearchBar", "TimerAction", "Busy", "TranslateDialog",
    "TranslatePicker", "VoicePlayer", "ChatPage"]
