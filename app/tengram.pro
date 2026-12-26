# The UI is a shared object (the Qnx/Cascades entry point) that the launcher's /bin/cascades loads; it calls the exported main().
TEMPLATE = lib
TARGET = tengram
CONFIG += qt warn_on release plugin
QT += declarative network sql gui
# QtGui links anyway (QtDeclarative needs it); QImage and QImageReader make the photo previews and thumbnails.
LIBS += -lbbcascades -lbbdevice -lbbdata -lbbsystem -lbbplatform -lbb -lbbutilityi18n -lslog2 -lbbpim -lbps -lasound -laudio_manager -lscreen -lcamapi
QMAKE_LFLAGS += -Wl,-rpath-link,$${QNX_DIR}/$${QNX_CPUDIR}/usr/lib/qt4/lib
QMAKE_CXXFLAGS += -Wno-psabi
# NEON (every BB10 CPU has it) speeds libwebp and Nv12Rotate.h. Plain -fstack-protector instead of the spec's -all: functions with local buffers keep their guard.
QMAKE_CFLAGS += -mfpu=neon
QMAKE_CXXFLAGS += -mfpu=neon
QMAKE_CFLAGS -= -fstack-protector-all
QMAKE_CXXFLAGS -= -fstack-protector-all
# gcc 4.8.3 for C++11 (the default 4.6.3 has no override or final). Qt and Cascades use Dinkumware (libcpp.so.4): the _cpp variant compiles with its headers and
# links 4.6.3's library, so one standard library is in the process. gnu++11: strict ISO hides the POSIX calls main.cpp makes. Not C++20: clang's libc++ would sit beside Dinkumware.
QMAKE_CC = qcc -V4.8.3,gcc_ntoarmv7le
QMAKE_CXX = qcc -V4.8.3,gcc_ntoarmv7le_cpp
QMAKE_LINK = $$QMAKE_CXX
QMAKE_LINK_SHLIB = $$QMAKE_CXX
QMAKE_LINK_C = $$QMAKE_CC
QMAKE_LINK_C_SHLIB = $$QMAKE_CC
QMAKE_CXXFLAGS += -std=gnu++11
LIBS += -L$$(QNX_TARGET)/armle-v7/lib/gcc/4.6.3 -lcpp

SOURCES += src/main.cpp src/core/EngineLink.cpp src/core/EngineLinkSend.cpp src/core/HubCard.cpp src/core/Prefs.cpp src/media/RoundPicture.cpp src/chatlist/ChatListModel.cpp src/chatlist/ChatListReader.cpp src/chatlist/ChatListFolders.cpp src/chatlist/Folders.cpp src/chatlist/FolderCalls.cpp src/chatlist/FolderEditor.cpp src/chatlist/FolderLinks.cpp src/chatlist/ChatPicker.cpp src/chatlist/FolderTabs.cpp src/core/ChatsDb.cpp src/stickers/EmojiModel.cpp src/chat/MessageModel.cpp src/chat/MessageModelHistory.cpp src/chat/MessageModelTranslate.cpp src/chat/MessageModelEvents.cpp src/chat/MessageModelMerge.cpp src/chat/MessageRows.cpp src/chat/MessageLoading.cpp src/chat/MessageReader.cpp src/cards/MessageCards.cpp src/chatlist/ChatRows.cpp src/chatlist/ChatRow.cpp src/chatlist/ChatRowMenu.cpp src/chatlist/SearchHeader.cpp src/chatlist/ChatSearch.cpp src/cards/MessageCard.cpp src/cards/MessageCardStyle.cpp src/cards/MessageCardParts.cpp src/cards/MessageCardFoot.cpp src/cards/MessageCardActions.cpp src/cards/MessageCardBubbles.cpp src/chat/Albums.cpp src/chat/MessageKinds.cpp src/chat/Polls.cpp src/chat/Pins.cpp src/chat/SharedRows.cpp src/chat/SharedMedia.cpp src/chat/SharedMediaItems.cpp src/chat/ChatController.cpp src/chat/ChatControllerPresence.cpp src/chat/ChatControllerSend.cpp src/chat/ChatControllerGroup.cpp src/chat/ChatControllerTranslate.cpp src/chat/ChatControllerReactions.cpp src/chat/ChatControllerThread.cpp src/chat/ChatControllerBots.cpp src/chat/ChatControllerInline.cpp src/people/ContactBook.cpp src/people/ContactInfo.cpp src/people/ContactPicker.cpp src/people/Reactors.cpp src/location/MapChooser.cpp src/location/MapPicker.cpp src/media/MediaData.cpp src/media/MediaOpener.cpp src/media/QrImage.cpp src/media/Waveform.cpp src/core/OpenRequests.cpp src/chat/Invites.cpp src/settings/MemoryPatch.cpp src/account/Privacy.cpp src/account/Profile.cpp src/calls/CallLog.cpp src/account/Sessions.cpp src/settings/Settings.cpp src/storage/Storage.cpp src/chatlist/TopicModel.cpp src/media/Sticker.cpp src/media/PreviewMaker.cpp src/media/StickerPlayer.cpp src/stickers/StickerPicker.cpp src/stickers/StickerPickerLoad.cpp src/stickers/StickerGrid.cpp src/core/LinkIo.cpp src/calls/Proximity.cpp src/calls/CallAudio.cpp src/calls/CallVideo.cpp src/calls/CameraEncoder.cpp src/video/VideoDecoder.cpp src/video/VideoFormat.cpp src/video/VideoOutput.cpp src/video/VideoWindow.cpp $$PWD/../lib/qrcodegen/qrcodegen.c
HEADERS += src/core/EngineLink.h src/core/StartingCall.h src/core/HubCard.h src/core/Prefs.h src/media/RoundPicture.h src/chatlist/ChatListModel.h src/chatlist/ChatListFolders.h src/chatlist/Folders.h src/chatlist/FolderCalls.h src/chatlist/FolderEditor.h src/chatlist/FolderLinks.h src/chatlist/ChatPicker.h src/chatlist/FolderTabs.h src/core/ChatsDb.h src/stickers/EmojiModel.h src/stickers/emojiTable.h src/stickers/emojiNames.h src/stickers/EmojiSearch.h src/core/drawable.h src/core/flagCodes.h src/chat/MessageModel.h src/chat/MessagePage.h src/chat/MessageRead.h src/chat/MessageReader.h src/cards/MessageCards.h src/chatlist/ChatRows.h src/chatlist/ChatRow.h src/chatlist/SearchHeader.h src/chatlist/ChatSearch.h src/cards/MessageCard.h src/core/CardStyle.h src/chat/Albums.h src/chat/MessageKinds.h src/chat/Polls.h src/chat/Pins.h src/chat/SharedRows.h src/chat/SharedMedia.h src/chat/ChatController.h src/people/ContactBook.h src/people/ContactInfo.h src/people/ContactPicker.h src/people/Reactors.h src/location/MapChooser.h src/location/MapPicker.h src/location/Mercator.h src/media/MediaData.h src/media/MediaOpener.h src/media/Mp4Length.h src/core/Moves.h src/core/dates.h src/core/colors.h src/media/QrImage.h src/media/Waveform.h src/core/OpenRequests.h src/chat/Invites.h src/settings/MemoryPatch.h src/account/Privacy.h src/account/Profile.h src/calls/CallLog.h src/account/Sessions.h src/settings/Settings.h src/storage/Storage.h src/chatlist/TopicModel.h src/media/Sticker.h src/media/PreviewMaker.h src/media/StickerPlayer.h src/stickers/StickerPicker.h src/stickers/StickerGrid.h src/core/sizes.h src/core/LinkIo.h src/calls/Proximity.h src/calls/CallAudio.h src/calls/CallPlayout.h src/calls/CallVideo.h src/calls/CameraEncoder.h src/video/VideoDecoder.h src/video/VideoWindow.h src/video/Nv12Rotate.h
SOURCES += src/chat/TextMenu.cpp
HEADERS += src/chat/TextMenu.h
SOURCES += $$files($$PWD/src/cards/*Bubble.cpp) $$files($$PWD/src/cards/LinkPreview.cpp)
HEADERS += $$files($$PWD/src/cards/*Bubble.h) $$files($$PWD/src/cards/LinkPreview.h)

INCLUDEPATH += $$PWD/src
# qmake 4.8 makes an object depend on the headers it includes only when they are found in DEPENDPATH: without it, a changed
# header rebuilt only the edited .cpp files and the others kept the old class layout (a crash in MessageCard::restyle).
DEPENDPATH += $$PWD/src
DESTDIR = app
OBJECTS_DIR = obj
MOC_DIR = moc

# gnu99, not c99: strict ISO C hides the POSIX functions SQLite's amalgamation calls.
INCLUDEPATH += $$PWD/../lib/qrcodegen
QMAKE_CFLAGS += -std=gnu99

# OpenMAX IL headers of VideoDecoder; the core is dlopen()ed from the phone, so nothing links.
INCLUDEPATH += $$PWD/../lib/omxil

# libwebp: decoder, demuxer and animation decoder only (an animated sticker shows its first frame). Threads off: a sticker is one small frame.
# With -mfpu=neon, __ARM_NEON__ is set and the NEON files decode; the SSE and MIPS files compile to empty stubs.
WEBP_DIR = $$PWD/../lib/libwebp
WEBP_DEC = alpha_dec buffer_dec frame_dec idec_dec io_dec quant_dec tree_dec vp8_dec vp8l_dec webp_dec
WEBP_DSP = alpha_processing alpha_processing_mips_dsp_r2 alpha_processing_neon alpha_processing_sse2 \
    alpha_processing_sse41 cpu dec dec_clip_tables dec_mips32 dec_mips_dsp_r2 dec_msa dec_neon dec_sse2 \
    dec_sse41 filters filters_mips_dsp_r2 filters_msa filters_neon filters_sse2 lossless \
    lossless_mips_dsp_r2 lossless_msa lossless_neon lossless_sse2 lossless_sse41 rescaler rescaler_mips32 \
    rescaler_mips_dsp_r2 rescaler_msa rescaler_neon rescaler_sse2 upsampling upsampling_mips_dsp_r2 \
    upsampling_msa upsampling_neon upsampling_sse2 upsampling_sse41 yuv yuv_mips32 yuv_mips_dsp_r2 \
    yuv_neon yuv_sse2 yuv_sse41
WEBP_UTILS = bit_reader_utils color_cache_utils filters_utils huffman_utils palette quant_levels_dec_utils \
    random_utils rescaler_utils thread_utils utils
for(f, WEBP_DEC): SOURCES += $$WEBP_DIR/src/dec/$${f}.c
for(f, WEBP_DSP): SOURCES += $$WEBP_DIR/src/dsp/$${f}.c
for(f, WEBP_UTILS): SOURCES += $$WEBP_DIR/src/utils/$${f}.c
SOURCES += $$WEBP_DIR/src/demux/demux.c $$WEBP_DIR/src/demux/anim_decode.c
INCLUDEPATH += $$WEBP_DIR $$WEBP_DIR/src

# rlottie needs C++14: it is built with clang into libtgs.so, which exports only its C API and ships in the bar's native/lib; the UI calls it as plain C.
INCLUDEPATH += $$PWD/../third_party/rlottie/inc
LIBS += -L$$PWD/../build/prefix/lib -ltgs -lz

# chats.db is SQLCipher: Qt 4.8.6's SQLite driver renamed QSQLCipherDriver (the phone's QtSql already has a QSQLiteDriver), on TDLib's SQLCipher amalgamation.
# Our libcrypto.a is built with clang and needs the __aeabi_mem* helpers of aeabi_mem.c, and -lsocket.
TD_SQLITE = $$PWD/../third_party/td/sqlite
SQLCIPHER_DIR = $$PWD/../lib/qtsqlcipher
SPIKE_DIR = $$PWD/../ui/sqlcipher
INCLUDEPATH += $$TD_SQLITE $$SQLCIPHER_DIR $$SPIKE_DIR $$PWD/../build/prefix/include
HEADERS += $$SQLCIPHER_DIR/qsql_sqlcipher.h $$SPIKE_DIR/tdsqlite_names.h
SOURCES += $$SQLCIPHER_DIR/qsql_sqlcipher.cpp $$TD_SQLITE/sqlite/sqlite3.c $$SPIKE_DIR/aeabi_mem.c
# TDLib's own flags for this file, without SQLITE_OMIT_DECLTYPE: Qt's driver asks for declared column types.
# Without HAVE_USLEEP SQLite sleeps in whole seconds, so every wait for the engine's write held the UI thread a full second.
DEFINES += OMIT_MEMLOCK SQLITE_DEFAULT_MEMSTATUS=0 SQLITE_DEFAULT_RECURSIVE_TRIGGERS=1 \
    SQLITE_DEFAULT_SYNCHRONOUS=1 SQLITE_DISABLE_LFS SQLITE_HAS_CODEC SQLITE_OMIT_DEPRECATED \
    SQLITE_OMIT_DESERIALIZE SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_PROGRESS_CALLBACK SQLITE_TEMP_STORE=2 \
    USE_PREAD=1 HAVE_USLEEP=1
# The C libraries' warnings (libwebp, SQLite) are silenced; the C++ ones stay on.
QMAKE_CFLAGS_WARN_ON = -w
LIBS += $$PWD/../build/prefix/lib/libcrypto.a -lsocket
QMAKE_LFLAGS += -Wl,--gc-sections
# Nothing of the static libcrypto may show in the library's dynamic symbols: a system library that uses the
# phone's own OpenSSL 1.0 (QtNetwork, say) would bind to ours, 3.5, and crash.
QMAKE_LFLAGS += -Wl,--exclude-libs,ALL
# Our globals (libwebp, qrcodegen, our classes) would bind to same-named symbols loaded before this shared object; -Bsymbolic binds our references to our own definitions.
QMAKE_LFLAGS += -Wl,-Bsymbolic

# lupdate reads the QML too.
CODECFORTR = UTF-8
CODECFORSRC = UTF-8
TRANSLATIONS = translations/tengram_it.ts \
    translations/tengram_fr.ts \
    translations/tengram_de.ts \
    translations/tengram_es.ts \
    translations/tengram_ru.ts \
    translations/tengram_uk.ts \
    translations/tengram_pl.ts \
    translations/tengram_hi.ts \
    translations/tengram_id.ts \
    translations/tengram_vi.ts
lupdate_only {
    SOURCES += assets/*.qml assets/errors.js
}
