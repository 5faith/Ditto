#include "test_framework.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>

#include "ditto/core/clip_format.h"
#include "ditto/platform/platform.h"
#include "ditto/ui/app_service.h"
#include "ditto/ui/main_window.h"
#include "ditto/ui/quick_paste_dialog.h"
#include "ditto/ui/settings_dialog.h"

using namespace ditto;
using namespace ditto::core;

namespace {

std::unique_ptr<platform::PlatformBackend> makeHeadlessBackend(const std::string& tag) {
    auto dir = ditto::test::uniqueTempDir("ditto-ui-" + tag);
    qputenv("DITTO_HEADLESS_DIR", QByteArray::fromStdString(dir.string()));
    return platform::createPlatformBackend("headless");
}

FormatMap textFormats(const std::string& text) {
    ClipContent content;
    content.text = text;
    return contentToFormatMap(content);
}

void flushEvents() {
    for (int i = 0; i < 4; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
    }
}

} // namespace

TEST_CASE(ui_service_capture_filter_prune_export_and_copy_buffers) {
    ui::AppService service(makeHeadlessBackend("service"));
    REQUIRE(service.initialize(DITTO_TEST_RESOURCES));

    service.config().setInt("General", "MaxClips", 2);
    service.config().setString("Capture", "IgnoredFormats", "HTML Format");
    service.startMonitoring();

    auto injectClipboard = [&](const std::string& text, bool withHtml) {
        ClipContent content;
        content.text = text;
        if (withHtml) content.html = "<b>" + text + "</b>";
        service.platform().clipboard->write(contentToFormatMap(content));
        flushEvents();
    };

    injectClipboard("first clip", true);
    auto clips = service.listClips("", SearchMode::Plain);
    REQUIRE(clips.size() == (size_t)1);
    CHECK_EQ(clips.front().text, std::string("first clip"));
    bool hasHtml = false;
    for (const auto& format : clips.front().formats) {
        if (format.name == kFormatHtml) hasHtml = true;
    }
    CHECK(!hasHtml);

    injectClipboard("second clip", false);
    injectClipboard("third clip", false);
    clips = service.listClips("", SearchMode::Plain);
    REQUIRE(clips.size() == (size_t)2);

    // Export, clear and re-import through the AppService file helpers.
    auto dir = ditto::test::uniqueTempDir("ditto-ui-export");
    const std::string xmlPath = (dir / "export.xml").string();
    CHECK_EQ(service.exportToFile(xmlPath), 2);
    service.repository().deleteAllClips();
    CHECK(service.listClips("", SearchMode::Plain).empty());
    CHECK_EQ(service.importFromFile(xmlPath), 2);
    clips = service.listClips("", SearchMode::Plain);
    REQUIRE(clips.size() == (size_t)2);

    // Copy buffers.
    CHECK(service.assignClipToBuffer(clips.front().id, 2));
    auto buffered = service.listClips("", SearchMode::Plain, -1, 2);
    REQUIRE(buffered.size() == (size_t)1);
    CHECK_EQ(buffered.front().id, clips.front().id);

    // Plain-text-only paste writes only CF_UNICODETEXT.
    ClipContent rich;
    rich.text = "rich only";
    rich.html = "<b>rich</b>";
    int64_t richId = service.repository().addContent(contentToFormatMap(rich), 0, true);
    CHECK(service.copyClip(richId, true));
    auto written = service.platform().clipboard->read();
    CHECK(written.count(kFormatUnicodeText) == 1);
    CHECK(written.count(kFormatHtml) == 0);

    CHECK(service.stats().clipCount >= 3);

    // Language and theme switching.
    service.config().setString("Appearance", "Language", "Chinese Simplified");
    service.applyLanguageFromConfig();
    CHECK_EQ(service.language().translate("Groups"), std::string("组"));

    service.config().setString("Appearance", "Theme", "Dark");
    service.applyThemeFromConfig();
    CHECK(service.theme().rgb("ListBoxOddRowsBG").has_value());

    service.config().setString("Appearance", "Theme", "System");
    service.applyThemeFromConfig();
    CHECK(service.theme().rgb("ListBoxOddRowsBG").has_value());
}

TEST_CASE(ui_widgets_refresh_selection_and_dialogs) {
    ui::AppService service(makeHeadlessBackend("widgets"));
    REQUIRE(service.initialize(DITTO_TEST_RESOURCES));
    service.config().setBool("QuickPaste", "AutoPaste", false);
    service.startMonitoring();
    service.platform().clipboard->write(textFormats("widget clip"));
    flushEvents();

    ui::MainWindow window(service);
    window.refresh();
    auto* list = window.findChild<QListWidget*>();
    REQUIRE(list != nullptr);
    REQUIRE(list->count() >= 1);
    list->setCurrentRow(0);

    QMetaObject::invokeMethod(&window, "pasteSelected", Qt::DirectConnection);
    flushEvents();
    auto clipboard = service.platform().clipboard->read();
    CHECK_EQ(formatMapToContent(clipboard).text, std::string("widget clip"));

    ui::QuickPasteDialog quick(service);
    quick.refresh();
    auto* quickList = quick.findChild<QListWidget*>();
    REQUIRE(quickList != nullptr);
    CHECK(quickList->count() >= 1);

    ui::SettingsDialog settings(service);
    settings.loadFromConfig();
    CHECK(settings.findChildren<QLineEdit*>().size() >= 2);

    service.config().setString("Appearance", "Language", "Chinese Simplified");
    service.applyLanguageFromConfig();
    window.retranslateUi();
    quick.retranslateUi();
    CHECK(!window.windowTitle().isEmpty());
}
