#include "backend.h"
#include "calculator.h"
#include "clipboard_history.h"
#include "emoji_catalog.h"
#include "file_index.h"
#include "google_search.h"
#include "omarchy_controls.h"
#include "settings_store.h"
#include "theme.h"
#include "usage_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrl>
#include <QUrlQuery>
#include <QtTest>
#include <atomic>
#include <cmath>

class FeaturesTests : public QObject {
    Q_OBJECT

private slots:
    void calculatorArithmeticAndSafety() {
        auto r = Calculator::evaluate(QStringLiteral("2 + 3 * 4"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("14"));

        r = Calculator::evaluate(QStringLiteral("2(3 + 4)^2"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("98"));

        r = Calculator::evaluate(QStringLiteral("10 \u00D7 6 \u00F7 3 \u2212 2"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("18"));

        r = Calculator::evaluate(QStringLiteral("1,000 + 250"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("1250"));

        r = Calculator::evaluate(QStringLiteral("sqrt(144) + max(2, 8, 5)"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("20"));

        r = Calculator::evaluate(QStringLiteral("log2(1024)"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("10"));

        r = Calculator::evaluate(QStringLiteral("15% of 240"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("36"));

        r = Calculator::evaluate(QStringLiteral("100 + 10%"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("110"));

        r = Calculator::evaluate(QStringLiteral("100 - 20%"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("80"));

        r = Calculator::evaluate(QStringLiteral("255 to hex"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("0xFF"));

        r = Calculator::evaluate(QStringLiteral("0x2A"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("42"));

        r = Calculator::evaluate(QStringLiteral("10 to bin"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("0b1010"));

        r = Calculator::evaluate(QStringLiteral("100 c to f"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("212 \u00B0F"));

        r = Calculator::evaluate(QStringLiteral("1 gib to mib"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("1024 MiB"));

        r = Calculator::evaluate(QStringLiteral("2 h to min"));
        QVERIFY(r.valid && !r.isError);
        QCOMPARE(r.formatted, QStringLiteral("120 min"));

        // Non-math queries must NOT trigger calculator.
        QVERIFY(!Calculator::evaluate(QStringLiteral("atlas")).valid);
        QVERIFY(!Calculator::evaluate(QStringLiteral("2026")).valid);
        QVERIFY(!Calculator::evaluate(QStringLiteral("v2")).valid);
        QVERIFY(!Calculator::evaluate(QStringLiteral("10 / 0")).valid);

        // Explicit '=' reports errors cleanly.
        r = Calculator::evaluate(QStringLiteral("= 10 / 0"));
        QVERIFY(r.valid && r.isError);
        QCOMPARE(r.formatted, QStringLiteral("Division by zero"));

        r = Calculator::evaluate(QStringLiteral("= 2^99999"));
        QVERIFY(r.valid && r.isError);
    }

    void usageStorePrivacyDecayAndPersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("usage.json"));

        UsageStore store(path);
        const qint64 now = 1700000000;

        // Private clipboard & transient calculator IDs must never be recorded.
        store.recordActivation(QStringLiteral("clip:0"), QStringLiteral("secret"), now);
        store.recordActivation(QStringLiteral("calc:result"), QStringLiteral("2+2"), now);
        QCOMPARE(store.itemCount(), 0);

        store.recordActivation(QStringLiteral("app:ghostty"), QStringLiteral("gh"), now);
        store.recordActivation(QStringLiteral("app:ghostty"), QStringLiteral("gh"), now);
        store.recordActivation(QStringLiteral("app:old"), QStringLiteral("gh"), now - 60 * 86400);

        const int freshBoost = store.scoreBoost(QStringLiteral("app:ghostty"), QStringLiteral("gh"), now);
        const int oldBoost = store.scoreBoost(QStringLiteral("app:old"), QStringLiteral("gh"), now);
        QVERIFY(freshBoost > oldBoost);
        QVERIFY(freshBoost > 0);

        QVERIFY(store.saveNow());
        const QFileDevice::Permissions perms = QFileInfo(path).permissions();
        QVERIFY(!(perms & QFileDevice::ReadGroup));
        QVERIFY(!(perms & QFileDevice::ReadOther));
        QVERIFY(!(perms & QFileDevice::WriteGroup));
        QVERIFY(!(perms & QFileDevice::WriteOther));

        UsageStore reloaded(path);
        QVERIFY(reloaded.load());
        QCOMPARE(reloaded.itemCount(), 2);
        QVERIFY(reloaded.scoreBoost(QStringLiteral("app:ghostty"), QStringLiteral("gh"), now) > 0);

        // Pruning caps total stored items.
        for (int i = 0; i < UsageStore::kMaxItems + 40; ++i)
            reloaded.recordActivation(QStringLiteral("app:item-%1").arg(i), {}, now + i);
        QCOMPARE(reloaded.itemCount(), UsageStore::kMaxItems);

        reloaded.reset();
        QCOMPARE(reloaded.itemCount(), 0);
        QVERIFY(!QFileInfo::exists(path));
    }

    void fileIndexExcludesSymlinksAndSearch() {
        QTemporaryDir rootDir;
        QTemporaryDir outsideDir;
        QVERIFY(rootDir.isValid() && outsideDir.isValid());

        auto touch = [](const QString &p) {
            QDir().mkpath(QFileInfo(p).absolutePath());
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("ok");
        };

        touch(rootDir.filePath(QStringLiteral("Finance/Invoice Q4.pdf")));
        touch(rootDir.filePath(QStringLiteral("Notes/invoice.txt")));
        touch(rootDir.filePath(QStringLiteral("node_modules/pkg/invoice.js")));
        touch(rootDir.filePath(QStringLiteral(".git/invoice_secret")));
        touch(rootDir.filePath(QStringLiteral("build/invoice_obj.o")));
        touch(rootDir.filePath(QStringLiteral(".hidden_file")));
        touch(outsideDir.filePath(QStringLiteral("outside_invoice.pdf")));
        QFile::link(outsideDir.path(), rootDir.filePath(QStringLiteral("escape_link")));

        const FileIndexSnapshot snap = FileIndex::build({rootDir.path()});
        QVERIFY(snap.count() >= 2);

        const QVector<FileHit> hits = FileIndex::search(snap, QStringLiteral("invoice"));
        QCOMPARE(hits.size(), 2);
        for (const FileHit &h : hits) {
            QVERIFY(!h.fullPath.contains(QLatin1String("node_modules")));
            QVERIFY(!h.fullPath.contains(QLatin1String(".git")));
            QVERIFY(!h.fullPath.contains(QLatin1String("build/")));
            QVERIFY(!h.fullPath.contains(QLatin1String("outside_invoice")));
        }

        // Exact prefix match ("invoice.txt") ranks cleanly ahead of longer basename.
        QCOMPARE(hits.first().name, QStringLiteral("invoice.txt"));

        // Cancellation returns empty snapshot cleanly.
        std::atomic<quint64> cancelGen{9};
        const FileIndexSnapshot cancelled = FileIndex::build({rootDir.path()}, 1000, &cancelGen, 1);
        QCOMPARE(cancelled.count(), 0);
    }

    void clipboardHistoryParsingAndOptInDefault() {
        LauncherSettings defaults;
        QCOMPARE(defaults.clipboardEnabled, false);
        QCOMPARE(defaults.calculatorEnabled, true);
        QCOMPARE(defaults.fileSearchEnabled, true);
        QCOMPARE(defaults.adaptiveRankingEnabled, true);

        const QByteArray json = R"([
            {"type":"text","text":"line 1\nline 2\t\tvalue"},
            {"type":"image","path":"/tmp/shot-123.png"},
            {"type":"text","text":""},
            {"type":"image","path":"relative/bad.png"}
        ])";

        QVector<ClipboardItem> items;
        QString err;
        QVERIFY(ClipboardHistory::parseJson(json, &items, &err));
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].type, QStringLiteral("text"));
        QCOMPARE(items[0].historyIndex, 0);
        QCOMPARE(items[0].preview, QStringLiteral("line 1 line 2 value"));
        QCOMPARE(items[1].type, QStringLiteral("image"));
        QCOMPARE(items[1].historyIndex, 1);
        QCOMPARE(items[1].preview, QStringLiteral("shot-123.png"));

        QVERIFY(!ClipboardHistory::parseJson(QByteArray("{not-json"), &items, &err));
    }

    void omarchyControlsAllowlistAndStatus() {
        bool stayAwake = false;
        QVERIFY(OmarchyControls::parseStayAwakeStatusJson(R"({"stay_awake":true})", &stayAwake));
        QVERIFY(stayAwake);
        QVERIFY(OmarchyControls::parseStayAwakeStatusJson(R"({"enabled":false})", &stayAwake));
        QVERIFY(!stayAwake);

        const auto cmds = OmarchyControls::curatedCommands();
        QVERIFY(cmds.size() >= 10);
        for (const auto &c : cmds) {
            QVERIFY(c.id.startsWith(QLatin1String("omarchy:")));
            QVERIFY(!c.executableName.contains(QLatin1Char('/')));
        }

        OmarchyControls controls(QStringLiteral("/nonexistent/nightlight"));
        auto testCmds = cmds.mid(0, 2);
        testCmds[0].available = true;
        testCmds[1].available = false;
        controls.setCommandsForTest(testCmds);

        QString err;
        QVERIFY(controls.runAllowlistedCommand(testCmds[0].id, &err));
        QCOMPARE(controls.lastRunCommandId(), testCmds[0].id);
        QVERIFY(!controls.runAllowlistedCommand(testCmds[1].id, &err));
        QVERIFY(!controls.runAllowlistedCommand(QStringLiteral("rm -rf /"), &err));

        // Verify power commands exist in the allowlist and require confirmation.
        bool hasShutdown = false;
        bool hasReboot = false;
        for (const auto &c : cmds) {
            if (c.id == QLatin1String("omarchy:shutdown")) {
                hasShutdown = true;
                QVERIFY(c.requiresConfirmation);
                QCOMPARE(c.executableName, QStringLiteral("omarchy-system"));
                QCOMPARE(c.args, QStringList{QStringLiteral("shutdown")});
            }
            if (c.id == QLatin1String("omarchy:reboot")) {
                hasReboot = true;
                QVERIFY(c.requiresConfirmation);
                QCOMPARE(c.executableName, QStringLiteral("omarchy-system"));
                QCOMPARE(c.args, QStringList{QStringLiteral("reboot")});
            }
        }
        QVERIFY(hasShutdown && hasReboot);
    }

    void emojiCatalogAndMode() {
        const auto &all = EmojiCatalog::all();
        QVERIFY(all.size() >= 150);
        for (const EmojiEntry &e : all) {
            QVERIFY(e.emoji && e.emoji[0] != '\0');
            QVERIFY(e.label && e.label[0] != '\0');
            QVERIFY(e.keywords && e.keywords[0] != '\0');
        }

        const QVector<int> rocketHits = EmojiCatalog::search(QStringLiteral("rocket"));
        QVERIFY(!rocketHits.isEmpty());
        QCOMPARE(QString::fromUtf8(all.at(rocketHits.first()).label), QStringLiteral("Rocket"));

        const QVector<int> shipHits = EmojiCatalog::search(QStringLiteral("deploy ship"));
        QVERIFY(!shipHits.isEmpty());

        const auto &categories = EmojiCatalog::categories();
        QCOMPARE(categories.size(), 8);
        int categorizedTotal = 0;
        for (const EmojiCategory &cat : categories) {
            QVERIFY(cat.id && cat.id[0] != '\0');
            QVERIFY(cat.title && cat.title[0] != '\0');
            QVERIFY(cat.icon && cat.icon[0] != '\0');
            QVERIFY(!EmojiCatalog::categoryTitle(QString::fromUtf8(cat.id)).isEmpty());
            const QVector<int> inCategory = EmojiCatalog::search({}, 500, QString::fromUtf8(cat.id));
            QVERIFY(!inCategory.isEmpty());
            categorizedTotal += inCategory.size();
            for (int idx : inCategory)
                QCOMPARE(QString::fromUtf8(all.at(idx).category), QString::fromUtf8(cat.id));
        }
        QCOMPARE(categorizedTotal, all.size());

        Backend backend(QStringLiteral("software"), Backend::Mode::Sample);
        backend.setQuery(QStringLiteral("em"));
        QVERIFY(backend.emojiMode());
        QCOMPARE(backend.emojiCategory(), QStringLiteral("Smileys"));
        QCOMPARE(backend.emojiCategoryTitle(), QStringLiteral("Smileys & emotion"));
        QVERIFY(!backend.emojiSearchActive());
        QVERIFY(backend.resultCount() >= 60);
        QCOMPARE(backend.selectedEntryKind(), QStringLiteral("EMOJI"));
        QCOMPARE(backend.emojiGridColumns(), 8);
        QCOMPARE(backend.emojiCategories().size(), 8);
        for (const QVariant &v : backend.results())
            QCOMPARE(v.toMap().value(QStringLiteral("subtitle")).toString(), QStringLiteral("Smileys"));

        backend.setQuery(QStringLiteral("em rocket"));
        QVERIFY(backend.emojiMode());
        QVERIFY(backend.emojiSearchActive());
        QVERIFY(backend.resultCount() >= 1);
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Rocket"));
        backend.activate();
        QCOMPARE(backend.lastOutcome().endsWith(QLatin1String(":copy-emoji")), true);

        // Frequently used emojis are available as a category without duplicating labels in the grid.
        const QVariantList freq = backend.frequentEmojis();
        QVERIFY(!freq.isEmpty());
        QCOMPARE(freq.first().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Rocket"));
        backend.setQuery(QStringLiteral("em"));
        QVERIFY(!backend.emojiSearchActive());
        backend.selectEmojiCategory(QStringLiteral("Frequent"));
        QVERIFY(!backend.emojiSearchActive());
        QCOMPARE(backend.emojiCategory(), QStringLiteral("Frequent"));
        QCOMPARE(backend.emojiCategoryTitle(), QStringLiteral("Frequently used"));
        QCOMPARE(backend.resultCount(), freq.size());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Rocket"));

        // Selecting a category while searching clears the search back to that category.
        backend.setQuery(QStringLiteral("em rocket"));
        QVERIFY(backend.emojiSearchActive());
        backend.selectEmojiCategory(QStringLiteral("Travel"));
        QCOMPARE(backend.query(), QStringLiteral("em "));
        QVERIFY(!backend.emojiSearchActive());
        QCOMPARE(backend.emojiCategory(), QStringLiteral("Travel"));
        QCOMPARE(backend.emojiCategoryTitle(), QStringLiteral("Travel & places"));
        QVERIFY(backend.resultCount() >= 10);
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Rocket"));
        backend.setEmojiCategory(QStringLiteral("NoSuchCategory"));
        QCOMPARE(backend.emojiCategory(), QStringLiteral("Travel"));
    }

    void googleSearchUrlsAndParsing() {
        LauncherSettings defaults;
        QCOMPARE(defaults.googleSearchEnabled, false);
        QCOMPARE(defaults.googleSearchPrefix, QStringLiteral("gg"));
        QCOMPARE(defaults.googleSuggestionsEnabled, true);

        const QUrl search = GoogleSearchClient::searchUrl(QStringLiteral("Linux Kernel & Qt"));
        QCOMPARE(search.scheme(), QStringLiteral("https"));
        QCOMPARE(search.host(), QStringLiteral("www.google.com"));
        QCOMPARE(search.path(), QStringLiteral("/search"));
        QCOMPARE(QUrlQuery(search).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded),
                 QStringLiteral("Linux Kernel & Qt"));

        const QUrl suggest = GoogleSearchClient::suggestUrl(QStringLiteral("cats & dogs"));
        QCOMPARE(suggest.scheme(), QStringLiteral("https"));
        QCOMPARE(suggest.host(), QStringLiteral("suggestqueries.google.com"));
        QCOMPARE(suggest.path(), QStringLiteral("/complete/search"));
        QCOMPARE(QUrlQuery(suggest).queryItemValue(QStringLiteral("client")), QStringLiteral("firefox"));
        QCOMPARE(QUrlQuery(suggest).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded),
                 QStringLiteral("cats & dogs"));

        const QByteArray payload = R"(["cats",["cats","cats movie","cats movie","",42,"  padded  query  ","top cap"]])";
        const QStringList parsed = GoogleSearchClient::parseSuggestions(payload, 8);
        QCOMPARE(parsed.size(), 4);
        QCOMPARE(parsed.at(0), QStringLiteral("cats"));
        QCOMPARE(parsed.at(1), QStringLiteral("cats movie"));
        QCOMPARE(parsed.at(2), QStringLiteral("padded query"));
        QCOMPARE(parsed.at(3), QStringLiteral("top cap"));
        QCOMPARE(GoogleSearchClient::parseSuggestions(payload, 2),
                 QStringList({QStringLiteral("cats"), QStringLiteral("cats movie")}));

        // XSSI prefixed payloads are handled; malformed and oversized payloads fail cleanly.
        QCOMPARE(GoogleSearchClient::parseSuggestions(")]}'\n[\"x\",[\"one\"]]"),
                 QStringList({QStringLiteral("one")}));
        QVERIFY(GoogleSearchClient::parseSuggestions("{not json").isEmpty());
        QVERIFY(GoogleSearchClient::parseSuggestions("[\"x\"]").isEmpty());
        QVERIFY(GoogleSearchClient::parseSuggestions(QByteArray(GoogleSearchClient::kMaxResponseBytes + 1, ' ')).isEmpty());
    }

    void googleSearchModeSuggestionsAndPrivacy() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        int requestCount = 0;
        QByteArray lastRequest;
        QHash<QTcpSocket *, QByteArray> buffers;
        connect(&server, &QTcpServer::newConnection, &server, [&]() {
            while (QTcpSocket *sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [&, sock]() {
                    QByteArray &buf = buffers[sock];
                    buf += sock->readAll();
                    if (!buf.contains("\r\n\r\n"))
                        return;
                    lastRequest = buf;
                    ++requestCount;
                    buffers.remove(sock);
                    const QByteArray body = R"(["cats",["cats","cats movie","cats musical"]])";
                    const QByteArray response =
                        "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: "
                        + QByteArray::number(body.size())
                        + "\r\nConnection: close\r\n\r\n" + body;
                    sock->write(response);
                    sock->disconnectFromHost();
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });

        Backend backend(QStringLiteral("software"), Backend::Mode::Sample);
        backend.setOpenUrlDisabledForTest(true);
        backend.setLaunchDisabledForTest(true);
        QVERIFY(!backend.googleSearchEnabled());
        backend.setGoogleSuggestEndpointForTest(
            QUrl(QStringLiteral("http://127.0.0.1:%1/complete/search").arg(server.serverPort())), 0);

        // Disabled by default: typing the prefix shows an explicit opt-in row and makes no network request.
        int dismissed = 0;
        connect(&backend, &Backend::dismissRequested, this, [&]() { ++dismissed; });
        backend.setQuery(QStringLiteral("gg cats"));
        QVERIFY(backend.googleMode());
        QCOMPARE(backend.resultCount(), 1);
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("google:enable"));
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Google search is off"));
        QTest::qWait(80);
        QCOMPARE(requestCount, 0);

        // Enter enables search explicitly and keeps the palette open on the same query.
        backend.activate();
        QVERIFY(backend.googleSearchEnabled());
        QCOMPARE(backend.googleSearchPrefix(), QStringLiteral("gg"));
        QCOMPARE(backend.lastOutcome(), QStringLiteral("google:enable"));
        QCOMPARE(dismissed, 0);
        QVERIFY(backend.googleMode());
        QVERIFY(backend.selectedEntryId() != QStringLiteral("google:enable"));
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Search Google for \"cats\""));

        QTRY_COMPARE_WITH_TIMEOUT(backend.resultCount(), 4, 3000);
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("google:search"));
        const QVariantList res = backend.results();
        QCOMPARE(res.at(0).toMap().value(QStringLiteral("groupLabel")).toString(),
                 QStringLiteral("GOOGLE · 4"));
        for (int i = 1; i < 4; ++i)
            QCOMPARE(res.at(i).toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("GOOGLE"));
        QCOMPARE(res.at(1).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("cats"));
        QCOMPARE(res.at(2).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("cats movie"));
        QCOMPARE(res.at(3).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("cats musical"));
        QVERIFY(lastRequest.startsWith("GET /complete/search?"));
        QVERIFY(lastRequest.contains("client=firefox"));
        QVERIFY(lastRequest.contains("q=cats"));

        // Enter on the direct row opens Google for the typed query (opaque outcome, no query logged).
        backend.setSelectedIndex(0);
        backend.activate();
        QCOMPARE(backend.lastOpenedUrl(), GoogleSearchClient::searchUrl(QStringLiteral("cats")).toString(QUrl::FullyEncoded));
        QCOMPARE(backend.lastOutcome(), QStringLiteral("google:search:open-google"));

        // Selecting a suggestion searches that suggestion.
        backend.setSelectedIndex(2);
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("cats movie"));
        backend.activate();
        QCOMPARE(backend.lastOpenedUrl(), GoogleSearchClient::searchUrl(QStringLiteral("cats movie")).toString(QUrl::FullyEncoded));
        QVERIFY(backend.lastOutcome().startsWith(QStringLiteral("google:s:")));
        QVERIFY(!backend.lastOutcome().contains(QStringLiteral("cats")));
        QCOMPARE(backend.usageItemCount(), 0);

        // Original query casing is preserved while typing.
        backend.setQuery(QStringLiteral("gg Linux Kernel"));
        QVERIFY(backend.googleMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Search Google for \"Linux Kernel\""));
        backend.activate();
        QCOMPARE(QUrlQuery(QUrl(backend.lastOpenedUrl())).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded),
                 QStringLiteral("Linux Kernel"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.resultCount(), 4, 3000);

        // Turning suggestions off leaves only the direct search row and issues no new requests.
        backend.setGoogleSuggestionsEnabled(false);
        QCOMPARE(backend.resultCount(), 1);
        const int requestsBefore = requestCount;
        backend.setQuery(QStringLiteral("gg silent"));
        QCOMPARE(backend.resultCount(), 1);
        QTest::qWait(120);
        QCOMPARE(requestCount, requestsBefore);

        // Re-enabling fetches suggestions again.
        backend.setGoogleSuggestionsEnabled(true);
        QCOMPARE(backend.resultCount(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(backend.resultCount(), 4, 3000);

        // Dismissing clears in-memory suggestions without issuing a network request.
        const int requestsBeforeClear = requestCount;
        backend.clearSensitiveCaches();
        QCOMPARE(backend.resultCount(), 1);
        QTest::qWait(80);
        QCOMPARE(requestCount, requestsBeforeClear);

        // Custom prefix and empty-prefix prompt.
        backend.setGoogleSearchPrefix(QStringLiteral("g"));
        backend.enterGoogleMode();
        QCOMPARE(backend.query(), QStringLiteral("g "));
        QVERIFY(backend.googleMode());
        QCOMPARE(backend.resultCount(), 0);
        QCOMPARE(backend.emptyMessage(), QStringLiteral("Type to search Google"));
        backend.setQuery(QStringLiteral("gg cats"));
        QVERIFY(!backend.googleMode());

        // Disabling the feature returns to the opt-in row and clears suggestions.
        backend.setQuery(QStringLiteral("g cats"));
        QVERIFY(backend.googleMode());
        backend.setGoogleSearchEnabled(false);
        QVERIFY(backend.googleMode());
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("google:enable"));
        QVERIFY(backend.googleSuggestionsForTest().isEmpty());
    }

    void settingsPersistenceRoundTrip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("settings.json"));
        const QString rootA = dir.filePath(QStringLiteral("docs"));
        QDir().mkpath(rootA);

        SettingsStore store(path);
        LauncherSettings s = LauncherSettings::defaults();
        s.calculatorEnabled = false;
        s.fileSearchEnabled = true;
        s.filePrefix = QStringLiteral("fd");
        s.includeFilesInGlobalSearch = false;
        s.fileSearchRoots = {rootA};
        s.clipboardEnabled = true;
        s.clipboardPrefix = QStringLiteral("clip");
        s.emojiEnabled = true;
        s.emojiPrefix = QStringLiteral(":");
        s.googleSearchEnabled = true;
        s.googleSearchPrefix = QStringLiteral("g");
        s.googleSuggestionsEnabled = false;
        s.adaptiveRankingEnabled = false;
        store.setSettings(s);
        QVERIFY(store.save());

        SettingsStore loaded(path);
        QVERIFY(loaded.load());
        QCOMPARE(loaded.settings().calculatorEnabled, false);
        QCOMPARE(loaded.settings().filePrefix, QStringLiteral("fd"));
        QCOMPARE(loaded.settings().includeFilesInGlobalSearch, false);
        QCOMPARE(loaded.settings().fileSearchRoots, QStringList{QDir::cleanPath(rootA)});
        QCOMPARE(loaded.settings().clipboardEnabled, true);
        QCOMPARE(loaded.settings().clipboardPrefix, QStringLiteral("clip"));
        QCOMPARE(loaded.settings().emojiEnabled, true);
        QCOMPARE(loaded.settings().emojiPrefix, QStringLiteral(":"));
        QCOMPARE(loaded.settings().googleSearchEnabled, true);
        QCOMPARE(loaded.settings().googleSearchPrefix, QStringLiteral("g"));
        QCOMPARE(loaded.settings().googleSuggestionsEnabled, false);
        QCOMPARE(loaded.settings().adaptiveRankingEnabled, false);
    }

    void backendEndToEndIntegration() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // Write fake Omarchy clipboard history.
        const QString clipPath = dir.filePath(QStringLiteral("clipboard-history.json"));
        {
            QFile f(clipPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(R"([{"type":"text","text":"hello clipboard world"}])");
        }

        // Write fake files.
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QDir().mkpath(docsDir);
        {
            QFile f(docsDir + QStringLiteral("/QuarterlyReport.pdf"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("pdf");
        }

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        backend.setLaunchDisabledForTest(true);
        backend.setSyncBookmarksForTest(true);
        backend.setSettingsConfigPathForTest(dir.filePath(QStringLiteral("settings.json")));
        backend.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        backend.setUsageStatePathForTest(dir.filePath(QStringLiteral("usage.json")));
        backend.setClipboardHistoryPathForTest(clipPath);
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));

        DesktopApp appAlpha;
        appAlpha.id = QStringLiteral("alpha-editor");
        appAlpha.name = QStringLiteral("Code Alpha");
        appAlpha.program = QStringLiteral("/bin/true");

        DesktopApp appBeta;
        appBeta.id = QStringLiteral("beta-editor");
        appBeta.name = QStringLiteral("Code Beta");
        appBeta.program = QStringLiteral("/bin/true");

        backend.setDesktopApps({appAlpha, appBeta});

        // 1. Calculator pinned first.
        backend.setQuery(QStringLiteral("42 * 2"));
        QVERIFY(backend.resultCount() >= 1);
        QCOMPARE(backend.selectedEntryKind(), QStringLiteral("CALC"));
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("84"));

        // 2. File search mode & global search.
        backend.setQuery(QStringLiteral("f quarterly"));
        QVERIFY(backend.fileMode());
        QCOMPARE(backend.resultCount(), 1);
        QCOMPARE(backend.selectedEntryKind(), QStringLiteral("FILE"));
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("QuarterlyReport.pdf"));

        backend.setQuery(QStringLiteral("quarterly"));
        QVERIFY(!backend.fileMode());
        QVERIFY(backend.resultCount() >= 1);
        QCOMPARE(backend.selectedEntryKind(), QStringLiteral("FILE"));

        // 3. Clipboard opt-in default off -> shows opt-in notice; enabled -> loads entries.
        backend.setQuery(QStringLiteral("cb"));
        QVERIFY(backend.clipboardMode());
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("launcher:enable-clipboard"));

        backend.setClipboardEnabled(true);
        backend.setQuery(QStringLiteral("cb hello"));
        QVERIFY(backend.clipboardMode());
        QCOMPARE(backend.resultCount(), 1);
        QCOMPARE(backend.selectedEntryKind(), QStringLiteral("CLIP"));
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("hello clipboard world"));

        // Hiding/cancelling clears sensitive clipboard cache and mode.
        backend.clearSensitiveCaches();
        QVERIFY(!backend.clipboardMode());

        // 4. Adaptive ranking promotes previously activated app.
        backend.setQuery(QStringLiteral("code"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("app:alpha-editor"));
        // Activate Beta 3 times under query "code".
        for (int i = 0; i < 3; ++i) {
            backend.setQuery(QStringLiteral("code"));
            int betaIdx = -1;
            const QVariantList res = backend.results();
            for (int j = 0; j < res.size(); ++j) {
                if (res[j].toMap().value(QStringLiteral("id")).toString() == QLatin1String("app:beta-editor")) {
                    betaIdx = j;
                    break;
                }
            }
            QVERIFY(betaIdx >= 0);
            backend.activateIndex(betaIdx);
        }
        backend.setQuery(QStringLiteral("code"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("app:beta-editor"));

        // Reset clears learned weights and restores default alphabetical tie-break on a fresh query.
        backend.resetUsageHistory();
        QCOMPARE(backend.usageItemCount(), 0);
        backend.clearActiveQuery();
        backend.setQuery(QStringLiteral("code"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("app:alpha-editor"));

        // 5. Fuzzy matching finds "Code Beta" with "cdbt".
        backend.setQuery(QStringLiteral("cdbt"));
        QVERIFY(backend.resultCount() >= 1);
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("app:beta-editor"));

        // 6. Power commands require confirmation drawer before running.
        OmarchyCommandSpec shutdownSpec;
        shutdownSpec.id = QStringLiteral("omarchy:shutdown");
        shutdownSpec.title = QStringLiteral("Shut Down");
        shutdownSpec.subtitle = QStringLiteral("Power off");
        shutdownSpec.verb = QStringLiteral("Confirm");
        shutdownSpec.executableName = QStringLiteral("omarchy-system");
        shutdownSpec.args = {QStringLiteral("shutdown")};
        shutdownSpec.requiresConfirmation = true;
        shutdownSpec.available = true;
        backend.omarchyControls()->setCommandsForTest({shutdownSpec});
        backend.setQuery(QStringLiteral("shutdown"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("omarchy:shutdown"));
        backend.activate();
        QVERIFY(backend.actionsOpen());
        QVERIFY(backend.omarchyControls()->lastRunCommandId().isEmpty());
        backend.activate();
        QCOMPARE(backend.omarchyControls()->lastRunCommandId(), QStringLiteral("omarchy:shutdown"));
    }

    void themeSymlinkSwapLiveReload() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString themeA = dir.filePath(QStringLiteral("themeA"));
        const QString themeB = dir.filePath(QStringLiteral("themeB"));
        const QString currentDir = dir.filePath(QStringLiteral("current"));
        QDir().mkpath(themeA);
        QDir().mkpath(themeB);
        QDir().mkpath(currentDir);

        auto writeColors = [](const QString &dirPath, const char *bg) {
            QFile f(dirPath + QStringLiteral("/colors.toml"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("background = \"") + bg + "\"\nforeground = \"#ffffff\"\naccent = \"#ff00aa\"\n");
        };
        writeColors(themeA, "#112233");
        writeColors(themeB, "#332211");

        const QString linkPath = currentDir + QStringLiteral("/theme");
        QVERIFY(QFile::link(themeA, linkPath));

        Theme theme(linkPath + QStringLiteral("/colors.toml"));
        QCOMPARE(theme.background().name(), QStringLiteral("#112233"));
        QVERIFY(theme.background().alphaF() < 1.0);

        // Swap symlink atomically like Omarchy theme-set does.
        QFile::remove(linkPath);
        QVERIFY(QFile::link(themeB, linkPath));
        QTRY_COMPARE_WITH_TIMEOUT(theme.background().name(), QStringLiteral("#332211"), 2000);
    }
};

QTEST_MAIN(FeaturesTests)
#include "features_tests.moc"
