#include "test_framework.h"

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <mutex>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "ditto/platform/headless_backend.h"
#include "ditto/platform/platform.h"
#include "ditto/platform/sync_service.h"

using namespace ditto;
using namespace ditto::platform;
using namespace ditto::core;

TEST_CASE(headless_clipboard_and_hotkeys) {
    auto backend = headless::createBackend();
    auto* clipboard = dynamic_cast<headless::HeadlessClipboard*>(backend->clipboard.get());
    auto* hotkeys = dynamic_cast<headless::HeadlessHotkeyManager*>(backend->hotkeys.get());
    REQUIRE(clipboard != nullptr);
    REQUIRE(hotkeys != nullptr);

    int changes = 0;
    REQUIRE(clipboard->startMonitoring([&] { ++changes; }));
    core::ClipContent content;
    content.text = "hello platform";
    REQUIRE(clipboard->write(core::contentToFormatMap(content)));
    CHECK_EQ(changes, 1);
    auto formats = clipboard->read();
    CHECK_EQ(core::formatMapToContent(formats).text, std::string("hello platform"));
    clipboard->inject(core::contentToFormatMap(content));
    CHECK_EQ(changes, 2);
    clipboard->stopMonitoring();
    clipboard->inject(formats);
    CHECK_EQ(changes, 2);

    bool fired = false;
    REQUIRE(hotkeys->registerHotkey(1, HotkeySpec::defaultQuickPaste(), [&] { fired = true; }));
    CHECK(hotkeys->isRegistered(1));
    CHECK_EQ(hotkeys->registeredSpec(1).toString(), std::string("Ctrl+`"));
    hotkeys->trigger(1);
    CHECK(fired);
    hotkeys->unregisterHotkey(1);
    CHECK(!hotkeys->isRegistered(1));
    fired = false;
    hotkeys->trigger(1);
    CHECK(!fired);

    HotkeySpec spec = HotkeySpec::fromString("Ctrl+Shift+Space");
    CHECK_EQ(spec.modifiers, (uint32_t)(kModCtrl | kModShift));
    CHECK_EQ(spec.key, std::string("Space"));
}

TEST_CASE(headless_tray_paste_autostart_paths) {
    auto backend = headless::createBackend();
    auto* tray = dynamic_cast<headless::HeadlessTrayIcon*>(backend->tray.get());
    auto* paste = dynamic_cast<headless::HeadlessPasteInjector*>(backend->paste.get());
    REQUIRE(tray != nullptr);
    REQUIRE(paste != nullptr);

    CHECK(tray->show());
    CHECK(tray->visible());
    tray->setTooltip("Ditto");
    CHECK_EQ(tray->tooltip(), std::string("Ditto"));
    std::string command;
    tray->setMenu({{"open", "Open", false}, TrayMenuItem::sep()}, [&](const std::string& id) { command = id; });
    tray->invoke("open");
    CHECK_EQ(command, std::string("open"));
    tray->hide();
    CHECK(!tray->visible());

    CHECK(paste->permissionState() == PermissionState::Granted);
    CHECK(paste->paste());
    CHECK_EQ(paste->pasteCount(), 1);
    paste->setPermissionState(PermissionState::Denied);
    CHECK(!paste->paste());
    CHECK(paste->requestPermission());
    CHECK(paste->permissionState() == PermissionState::Granted);

    CHECK(backend->autostart->isEnabled() == false || backend->autostart->setEnabled(true, "/tmp/ditto"));
    CHECK(backend->autostart->setEnabled(true, "/opt/ditto/ditto"));
    CHECK(backend->autostart->isEnabled());
    CHECK(backend->autostart->setEnabled(false, "/opt/ditto/ditto"));
    CHECK(!backend->autostart->isEnabled());

    CHECK(!backend->paths->dataDir().empty());
    CHECK(backend->paths->databasePath().find("Ditto.db") != std::string::npos);
    auto info = backend->windowTracker->foregroundWindow();
    CHECK(!info.appName.empty());
    CHECK(backend->windowTracker->focusWindow(info.handle));
}

TEST_CASE(sync_protocol_and_loopback_socket) {
    sync::Message message;
    message.type = sync::MessageType::Clip;
    message.name = "clip";
    message.payload = {'h', 'e', 'l', 'l', 'o'};
    auto bytes = sync::encodeMessage(message);
    sync::Message decoded;
    REQUIRE(sync::decodeMessage(bytes, decoded));
    CHECK(decoded.type == sync::MessageType::Clip);
    CHECK_EQ(decoded.name, message.name);
    CHECK(decoded.payload == message.payload);

    auto backend = platform::createPlatformBackend("headless");
    auto server = backend->network->createTcp();
    REQUIRE(server->bind(0));
    CHECK(server->localPort() > 0);
    REQUIRE(server->listen(1));
    auto client = backend->network->createTcp();
    REQUIRE(client->connect("127.0.0.1", server->localPort()));
    auto accepted = server->accept();
    REQUIRE(accepted != nullptr);

    REQUIRE(sync::writeMessage(*client, message));
    sync::Message received;
    REQUIRE(sync::readMessage(*accepted, received));
    CHECK_EQ(received.name, std::string("clip"));
    CHECK(received.payload == message.payload);

    server->close();
    client->close();
}

TEST_CASE(platform_factory_headless) {
    auto backend = platform::createPlatformBackend("headless");
    REQUIRE(backend != nullptr);
    CHECK_EQ(backend->name, std::string("headless"));
    CHECK(backend->clipboard != nullptr);
    CHECK(backend->hotkeys != nullptr);
    CHECK(backend->network != nullptr);
    CHECK(backend->secretStore != nullptr);
}

TEST_CASE(secret_store_roundtrip) {
    auto backend = headless::createBackend();
    REQUIRE(backend->secretStore != nullptr);
    auto& store = *backend->secretStore;
    CHECK(store.isSupported());
    CHECK(store.setSecret("master-password", "s3cret-value"));
    auto loaded = store.getSecret("master-password");
    REQUIRE(loaded.has_value());
    CHECK_EQ(*loaded, std::string("s3cret-value"));

    CHECK(store.setSecret("empty-secret", ""));
    auto empty = store.getSecret("empty-secret");
    REQUIRE(empty.has_value());
    CHECK(empty->empty());

    CHECK(store.deleteSecret("master-password"));
    CHECK(!store.getSecret("master-password").has_value());
    CHECK(!store.deleteSecret("missing-key"));

    // Keys are hex-encoded into safe filenames; traversal-like keys stay inside
    // the secret directory and POSIX files are owner-only (0600).
    CHECK(store.setSecret("../escape", "safe"));
    auto escaped = store.getSecret("../escape");
    REQUIRE(escaped.has_value());
    CHECK_EQ(*escaped, std::string("safe"));
#ifndef _WIN32
    const auto secretFile = std::filesystem::path(backend->paths->configDir()) / "secrets" /
                            "2e2e2f657363617065.sec";
    struct stat st{};
    REQUIRE(::stat(secretFile.c_str(), &st) == 0);
    CHECK_EQ(st.st_mode & 0777u, 0600u);
#endif
}

TEST_CASE(sync_server_client_clip_and_file) {
    auto backend = headless::createBackend();
    std::mutex mutex;
    std::condition_variable cv;
    std::string receivedText;
    std::string receivedFileName;
    std::vector<uint8_t> receivedFileData;
    bool gotClip = false;
    bool gotFile = false;

    SyncHandlers handlers;
    handlers.onClip = [&](const std::string& text) {
        std::lock_guard<std::mutex> lock(mutex);
        receivedText = text;
        gotClip = true;
        cv.notify_all();
    };
    handlers.onFile = [&](const std::string& name, const std::vector<uint8_t>& data) {
        std::lock_guard<std::mutex> lock(mutex);
        receivedFileName = name;
        receivedFileData = data;
        gotFile = true;
        cv.notify_all();
    };

    SyncServer server(*backend->network, 0, handlers);
    REQUIRE(server.start());
    CHECK(server.isRunning());
    const uint16_t port = server.port();
    REQUIRE(port > 0);

    CHECK(syncSendClip(*backend->network, "127.0.0.1", port, "lan sync hello"));
    {
        std::unique_lock<std::mutex> lock(mutex);
        REQUIRE(cv.wait_for(lock, std::chrono::seconds(3), [&] { return gotClip; }));
        CHECK_EQ(receivedText, std::string("lan sync hello"));
    }

    std::vector<uint8_t> fileData = {'f', 'i', 'l', 'e', 0, 1, 2};
    CHECK(syncSendFile(*backend->network, "127.0.0.1", port, "note.txt", fileData));
    {
        std::unique_lock<std::mutex> lock(mutex);
        REQUIRE(cv.wait_for(lock, std::chrono::seconds(3), [&] { return gotFile; }));
        CHECK_EQ(receivedFileName, std::string("note.txt"));
        CHECK(receivedFileData == fileData);
    }

    server.stop();
    CHECK(!server.isRunning());
    CHECK(!syncSendClip(*backend->network, "127.0.0.1", port, "after stop"));
}
