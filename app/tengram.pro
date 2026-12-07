# Tengram's UI is a shared object, the bar's Qnx/Cascades entry point, which the launcher's /bin/cascades (already holding
# Cascades and Qt) loads and whose exported main() it calls. Built by scripts/build-ui.sh, out of tree in build/ui.
TEMPLATE = lib
TARGET = tengram
CONFIG += qt warn_on release plugin
QT += declarative network sql gui
# QtGui links anyway (QtDeclarative needs it); QImage and QImageReader make the photo previews and the
# thumbnail sent with a photo (step 6.3), since the engine decodes no picture.
LIBS += -lbbcascades -lbbdevice -lbbdata -lbbsystem -lbbplatform -lbb -lbbutilityi18n -lslog2 -lbbpim -lbps -lasound -laudio_manager -lscreen -lcamapi
QMAKE_LFLAGS += -Wl,-rpath-link,$${QNX_DIR}/$${QNX_CPUDIR}/usr/lib/qt4/lib
QMAKE_CXXFLAGS += -Wno-psabi
# NEON (every BB10 CPU has it): libwebp decodes 1.3-2.4x faster and Nv12Rotate.h turns video frames 2-3.5x faster. And the
# spec's -fstack-protector-all becomes plain -fstack-protector (functions with local buffers keep their guard): 6-14% more
# on libwebp. Measured on the Q20 with HyperBerry, 2026-11-27.
QMAKE_CFLAGS += -mfpu=neon
QMAKE_CXXFLAGS += -mfpu=neon
QMAKE_CFLAGS -= -fstack-protector-all
QMAKE_CXXFLAGS -= -fstack-protector-all
# gcc 4.8.3 and C++11 (the user, 2026-11-20). The spec's qcc -Vgcc_ntoarmv7le takes the NDK's default, gcc 4.6.3, whose C++11
# is partial (no override or final). 4.8.3 ships in the same NDK, but with GNU libstdc++ only (lib/gcc/4.8.3), and Qt and
# Cascades are built against Dinkumware (libcpp.so.4). So C++ is compiled by 4.8.3's _cpp variant (Dinkumware's headers) and
# linked against 4.6.3's Dinkumware library, the libcpp.so.4 Qt and Cascades load: one standard library in the process, as
# before. gnu++11, not c++11: strict ISO hides the POSIX calls main.cpp makes (open, getpid, clock_gettime). Not C++20: clang's
# libc++ would sit beside Dinkumware (the engine and libtgs.so are clang's, and libtgs.so shows the UI a C API only).
QMAKE_CC = qcc -V4.8.3,gcc_ntoarmv7le
QMAKE_CXX = qcc -V4.8.3,gcc_ntoarmv7le_cpp
QMAKE_LINK = $$QMAKE_CXX
QMAKE_LINK_SHLIB = $$QMAKE_CXX
QMAKE_LINK_C = $$QMAKE_CC
QMAKE_LINK_C_SHLIB = $$QMAKE_CC
QMAKE_CXXFLAGS += -std=gnu++11
LIBS += -L$$(QNX_TARGET)/armle-v7/lib/gcc/4.6.3 -lcpp

SOURCES += src/main.cpp src/core/EngineLink.cpp src/core/Prefs.cpp src/media/RoundPicture.cpp src/chatlist/ChatListModel.cpp src/core/ChatsDb.cpp src/stickers/EmojiModel.cpp src/chat/MessageModel.cpp src/chat/MessageRows.cpp src/cards/MessageCards.cpp src/chatlist/ChatRows.cpp src/chatlist/ChatSearch.cpp src/cards/MessageCard.cpp src/cards/MessageCardActions.cpp src/cards/MessageCardBubbles.cpp src/chat/Albums.cpp src/chat/MessageKinds.cpp src/chat/Polls.cpp src/chat/Pins.cpp src/chat/ChatController.cpp src/chat/ChatControllerGroup.cpp src/chat/ChatControllerTranslate.cpp src/chat/ChatControllerReactions.cpp src/chat/ChatControllerThread.cpp src/people/ContactBook.cpp src/people/ContactInfo.cpp src/people/ContactPicker.cpp src/location/MapChooser.cpp src/location/MapPicker.cpp src/media/MediaData.cpp src/media/MediaOpener.cpp src/media/QrImage.cpp src/media/Waveform.cpp src/core/OpenRequests.cpp src/chat/Invites.cpp src/settings/MemoryPatch.cpp src/settings/Privacy.cpp src/people/Profile.cpp src/calls/CallLog.cpp src/settings/Sessions.cpp src/settings/Settings.cpp src/settings/Storage.cpp src/chatlist/TopicModel.cpp src/media/Sticker.cpp src/media/PreviewMaker.cpp src/media/StickerPlayer.cpp src/stickers/StickerPicker.cpp src/stickers/StickerGrid.cpp src/core/LinkIo.cpp src/calls/Proximity.cpp src/calls/CallAudio.cpp src/calls/CallVideo.cpp src/calls/CameraEncoder.cpp src/video/VideoDecoder.cpp src/video/VideoFormat.cpp src/video/VideoOutput.cpp src/video/VideoWindow.cpp $$PWD/../lib/qrcodegen/qrcodegen.c
HEADERS += src/core/EngineLink.h src/core/Prefs.h src/media/RoundPicture.h src/chatlist/ChatListModel.h src/core/ChatsDb.h src/stickers/EmojiModel.h src/stickers/emojiTable.h src/chat/MessageModel.h src/cards/MessageCards.h src/chatlist/ChatRows.h src/chatlist/ChatSearch.h src/cards/MessageCard.h src/core/CardStyle.h src/chat/Albums.h src/chat/MessageKinds.h src/chat/Polls.h src/chat/Pins.h src/chat/ChatController.h src/people/ContactBook.h src/people/ContactInfo.h src/people/ContactPicker.h src/location/MapChooser.h src/location/MapPicker.h src/location/Mercator.h src/media/MediaData.h src/media/MediaOpener.h src/media/Mp4Length.h src/core/Moves.h src/core/dates.h src/core/colors.h src/media/QrImage.h src/media/Waveform.h src/core/OpenRequests.h src/chat/Invites.h src/settings/MemoryPatch.h src/settings/Privacy.h src/people/Profile.h src/calls/CallLog.h src/settings/Sessions.h src/settings/Settings.h src/settings/Storage.h src/chatlist/TopicModel.h src/media/Sticker.h src/media/PreviewMaker.h src/media/StickerPlayer.h src/stickers/StickerPicker.h src/stickers/StickerGrid.h src/core/sizes.h src/core/LinkIo.h src/calls/Proximity.h src/calls/CallAudio.h src/calls/CallVideo.h src/calls/CameraEncoder.h src/video/VideoDecoder.h src/video/VideoWindow.h src/video/Nv12Rotate.h
# The cards' bubbles (step 8.6b), one class each: whichever are written so far.
SOURCES += $$files($$PWD/src/cards/*Bubble.cpp) $$files($$PWD/src/cards/LinkPreview.cpp)
HEADERS += $$files($$PWD/src/cards/*Bubble.h) $$files($$PWD/src/cards/LinkPreview.h)

INCLUDEPATH += $$PWD/src
DESTDIR = app
OBJECTS_DIR = obj
MOC_DIR = moc

# qrcodegen is C99, fetched by scripts/fetch-qrcodegen.sh. gnu99 and not c99, which is strict ISO C and hides the
# POSIX functions (open, fcntl, pthread_mutexattr_settype) that SQLite's amalgamation calls: it does not compile.
INCLUDEPATH += $$PWD/../lib/qrcodegen
QMAKE_CFLAGS += -std=gnu99

# The OpenMAX IL headers of VideoDecoder, fetched by scripts/fetch-omxil.sh; the core itself is
# dlopen()ed from the phone (/base/lib/libOmxCore.so), so nothing links.
INCLUDEPATH += $$PWD/../lib/omxil

# libwebp 1.4.0, fetched by scripts/fetch-libwebp.sh: the decoder only (sticker pictures, step 6.5b),
# the files of its makefile.unix's DEC_OBJS, DSP_DEC_OBJS and UTILS_DEC_OBJS, and the demuxer with
# the animation decoder (an animated sticker shows its first frame). The sources include "src/..."
# (lib/libwebp) and <webp/decode.h> (lib/libwebp/src). Threads stay off (no WEBP_USE_THREAD): a
# sticker is one small frame. With -mfpu=neon (above) __ARM_NEON__ is set and libwebp's NEON files
# decode; its SSE and MIPS files compile to empty stubs.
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

# rlottie, for the animated stickers (src/media/StickerPlayer.cpp, docs/stickers-plan.md): it needs C++14, so scripts/build-tgs.sh
# builds it with clang into build/prefix/lib/libtgs.so, which exports only its C API (rlottie_capi.h) and ships in the bar's
# native/lib. The UI calls it as plain C; zlib (the phone's) unzips the .tgs.
INCLUDEPATH += $$PWD/../third_party/rlottie/inc
LIBS += -L$$PWD/../build/prefix/lib -ltgs -lz

# chats.db is SQLCipher (src/core/ChatsDb.cpp): Qt 4.8.6's own SQLite driver, renamed QSQLCipherDriver by
# scripts/fetch-qtsqlcipher.sh (the phone's QtSql already has a QSQLiteDriver), on TDLib's SQLCipher
# amalgamation. ui/sqlcipher/ is the spike with its test; these are its flags.
# Our libcrypto.a is built with clang and needs the __aeabi_mem* helpers of aeabi_mem.c, and -lsocket.
TD_SQLITE = $$PWD/../third_party/td/sqlite
SQLCIPHER_DIR = $$PWD/../lib/qtsqlcipher
SPIKE_DIR = $$PWD/../ui/sqlcipher
INCLUDEPATH += $$TD_SQLITE $$SQLCIPHER_DIR $$SPIKE_DIR $$PWD/../build/prefix/include
HEADERS += $$SQLCIPHER_DIR/qsql_sqlcipher.h $$SPIKE_DIR/tdsqlite_names.h
SOURCES += $$SQLCIPHER_DIR/qsql_sqlcipher.cpp $$TD_SQLITE/sqlite/sqlite3.c $$SPIKE_DIR/aeabi_mem.c
# TDLib's own flags for this file (third_party/td/sqlite/CMakeLists.txt), without SQLITE_OMIT_DECLTYPE:
# Qt's driver asks for declared column types. HAVE_USLEEP is TDLib's too (its non-Windows line): without it SQLite
# sleeps in whole seconds, so every wait for the engine's write (a busy lock, a WAL read retry of a few microseconds)
# held the UI thread a full second ("ui: stalled 1002 ms" while a chat opened, 1.0.5.204's profile, 2026-11-28).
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
# As a shared object loaded into a process that already holds the system's libraries, our own globals (libwebp, qrcodegen,
# our classes) would otherwise bind to a same-named symbol loaded before us; -Bsymbolic binds our references to our own
# definitions.
QMAKE_LFLAGS += -Wl,-Bsymbolic

# lupdate reads the QML too; scripts/build-ui.sh turns the .ts into the .qm the bar ships.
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
