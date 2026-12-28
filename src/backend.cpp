#include "backend.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QVariantMap>
#include <algorithm>
#include <chrono>

namespace {

qint64 monotonicNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

} // namespace

Backend::Backend(const QString &backendName, QObject *parent)
    : QObject(parent)
    , m_entries(sampleEntries())
    , m_backendName(backendName) {
    recomputeFilter();
}

QVector<Entry> Backend::sampleEntries() {
    return {
        {
            QStringLiteral("worktree:atlas-fix-login"),
            QStringLiteral("WORKTREE"),
            QStringLiteral("WT"),
            QStringLiteral("Atlas · fix-login"),
            QStringLiteral("workspace 4 · editor · ~/Work/atlas-fix-login"),
            QStringLiteral("Focus"),
            QStringLiteral("atlas fix login branch editor worktree ws4"),
            {
                {QStringLiteral("focus-editor"), QStringLiteral("Focus editor window"), QStringLiteral("Switch to workspace 4"), QStringLiteral("Enter")},
                {QStringLiteral("focus-terminal"), QStringLiteral("Focus linked terminal"), QStringLiteral("Ghostty · fix-login"), QStringLiteral("Alt+T")},
                {QStringLiteral("open-folder"), QStringLiteral("Open worktree folder"), QStringLiteral("~/Work/atlas-fix-login"), QStringLiteral("Alt+O")},
                {QStringLiteral("copy-path"), QStringLiteral("Copy canonical path"), QStringLiteral("/home/user/Work/atlas-fix-login"), QStringLiteral("Alt+C")},
                {QStringLiteral("new-window"), QStringLiteral("Open new editor window"), QStringLiteral("Explicit new instance"), QStringLiteral("Alt+N")},
            },
        },
        {
            QStringLiteral("worktree:atlas-main"),
            QStringLiteral("WORKTREE"),
            QStringLiteral("WT"),
            QStringLiteral("Atlas · main"),
            QStringLiteral("workspace 2 · editor · ~/Work/atlas"),
            QStringLiteral("Focus"),
            QStringLiteral("atlas main branch editor worktree ws2"),
            {
                {QStringLiteral("focus-editor"), QStringLiteral("Focus editor window"), QStringLiteral("Switch to workspace 2"), QStringLiteral("Enter")},
                {QStringLiteral("focus-terminal"), QStringLiteral("Focus linked terminal"), QStringLiteral("Ghostty · main"), QStringLiteral("Alt+T")},
                {QStringLiteral("open-folder"), QStringLiteral("Open worktree folder"), QStringLiteral("~/Work/atlas"), QStringLiteral("Alt+O")},
                {QStringLiteral("copy-path"), QStringLiteral("Copy canonical path"), QStringLiteral("/home/user/Work/atlas"), QStringLiteral("Alt+C")},
            },
        },
        {
            QStringLiteral("window:chrome"),
            QStringLiteral("WINDOW"),
            QStringLiteral("WIN"),
            QStringLiteral("Google Chrome"),
            QStringLiteral("workspace 1 · 5 tabs · localhost:3000"),
            QStringLiteral("Focus"),
            QStringLiteral("chrome browser web tabs localhost ws1"),
            {
                {QStringLiteral("focus-window"), QStringLiteral("Focus existing window"), QStringLiteral("workspace 1"), QStringLiteral("Enter")},
                {QStringLiteral("new-window"), QStringLiteral("Open new Chrome window"), QStringLiteral("Launch fresh window"), QStringLiteral("Alt+N")},
                {QStringLiteral("new-incognito"), QStringLiteral("Open incognito window"), QStringLiteral("Private browsing"), QStringLiteral("Alt+I")},
            },
        },
        {
            QStringLiteral("terminal:ghostty-launcher"),
            QStringLiteral("TERMINAL"),
            QStringLiteral("TERM"),
            QStringLiteral("Ghostty · omarchy-launcher"),
            QStringLiteral("workspace 3 · zsh · ~/Work/omarchy-launcher"),
            QStringLiteral("Focus"),
            QStringLiteral("ghostty terminal shell zsh launcher ws3"),
            {
                {QStringLiteral("focus-term"), QStringLiteral("Focus terminal"), QStringLiteral("workspace 3"), QStringLiteral("Enter")},
                {QStringLiteral("new-term"), QStringLiteral("Open new terminal"), QStringLiteral("Same working directory"), QStringLiteral("Alt+N")},
                {QStringLiteral("copy-cwd"), QStringLiteral("Copy working directory"), QStringLiteral("~/Work/omarchy-launcher"), QStringLiteral("Alt+C")},
            },
        },
        {
            QStringLiteral("omarchy:night-light"),
            QStringLiteral("OMARCHY"),
            QStringLiteral("SYS"),
            QStringLiteral("Night Light"),
            QStringLiteral("currently off · warm color temperature"),
            QStringLiteral("Toggle"),
            QStringLiteral("night light sunset warm hyprsunset blue omarchy toggle"),
            {
                {QStringLiteral("toggle"), QStringLiteral("Toggle Night Light"), QStringLiteral("Switch warm tint on or off"), QStringLiteral("Enter")},
                {QStringLiteral("enable-warm"), QStringLiteral("Enable warm preset (4200K)"), QStringLiteral("Explicit override"), QStringLiteral("Alt+W")},
                {QStringLiteral("reset-auto"), QStringLiteral("Reset schedule"), QStringLiteral("Follow sunset schedule"), QStringLiteral("Alt+R")},
            },
        },
        {
            QStringLiteral("omarchy:theme"),
            QStringLiteral("OMARCHY"),
            QStringLiteral("SYS"),
            QStringLiteral("Theme · Catppuccin"),
            QStringLiteral("desktop appearance · live preview"),
            QStringLiteral("Switch"),
            QStringLiteral("theme appearance colors dark light catppuccin omarchy"),
            {
                {QStringLiteral("preview"), QStringLiteral("Preview theme"), QStringLiteral("Apply temporarily"), QStringLiteral("Enter")},
                {QStringLiteral("apply"), QStringLiteral("Apply theme"), QStringLiteral("Persist across apps"), QStringLiteral("Alt+A")},
                {QStringLiteral("restore"), QStringLiteral("Restore previous theme"), QStringLiteral("Cancel preview"), QStringLiteral("Alt+R")},
            },
        },
        {
            QStringLiteral("file:invoice-q4"),
            QStringLiteral("FILE"),
            QStringLiteral("FILE"),
            QStringLiteral("Invoice Q4.pdf"),
            QStringLiteral("~/Documents/Finance · modified yesterday"),
            QStringLiteral("Open"),
            QStringLiteral("invoice q4 pdf document finance yesterday file"),
            {
                {QStringLiteral("open-file"), QStringLiteral("Open PDF"), QStringLiteral("Default viewer"), QStringLiteral("Enter")},
                {QStringLiteral("reveal"), QStringLiteral("Reveal containing folder"), QStringLiteral("~/Documents/Finance"), QStringLiteral("Alt+O")},
                {QStringLiteral("copy-path"), QStringLiteral("Copy file path"), QStringLiteral("~/Documents/Finance/Invoice Q4.pdf"), QStringLiteral("Alt+C")},
            },
        },
        {
            QStringLiteral("launcher:settings"),
            QStringLiteral("LAUNCHER"),
            QStringLiteral("CFG"),
            QStringLiteral("Settings"),
            QStringLiteral("shortcut, appearance and enabled sources"),
            QStringLiteral("Open"),
            QStringLiteral("settings config preferences shortcut diagnostics ranking"),
            {
                {QStringLiteral("open-settings"), QStringLiteral("Open settings"), QStringLiteral("Configure palette"), QStringLiteral("Enter")},
                {QStringLiteral("diagnostics"), QStringLiteral("Show renderer diagnostics"), QStringLiteral("Layer-shell & backend status"), QStringLiteral("Alt+D")},
                {QStringLiteral("reset-ranking"), QStringLiteral("Reset local ranking"), QStringLiteral("Clear learned weights"), QStringLiteral("Alt+R")},
            },
        },
    };
}

int Backend::scoreText(const QString &title, const QString &subtitle, const QString &keywords, const QString &queryLower) {
    if (queryLower.isEmpty())
        return 100;
    const QString t = title.toLower();
    const QString sub = subtitle.toLower();
    const QString kw = keywords.toLower();
    const QStringList tokens = queryLower.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (tokens.isEmpty())
        return 100;

    int total = 0;
    for (const QString &tok : tokens) {
        if (t == tok)
            total += 120;
        else if (t.startsWith(tok))
            total += 90;
        else if (t.contains(tok))
            total += 60;
        else if (sub.contains(tok))
            total += 35;
        else if (kw.contains(tok))
            total += 20;
        else
            return 0;
    }
    return total;
}

QString Backend::popLastWord(const QString &s) {
    qsizetype i = s.size();
    while (i > 0 && s.at(i - 1).isSpace())
        --i;
    while (i > 0 && !s.at(i - 1).isSpace())
        --i;
    return s.left(i);
}

quint64 Backend::percentileUs(const QVector<quint64> &samples, int pct) {
    if (samples.isEmpty())
        return 0;
    QVector<quint64> sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    const qsizetype n = sorted.size();
    const qsizetype rank = (n * pct + 99) / 100;
    const qsizetype idx = std::clamp<qsizetype>(rank - 1, 0, n - 1);
    return sorted.at(idx);
}

void Backend::setQuery(const QString &q) {
    if (m_query == q)
        return;
    m_query = q;
    emit queryChanged();
    recomputeFilter();
}

void Backend::setActionQuery(const QString &q) {
    if (m_actionQuery == q)
        return;
    m_actionQuery = q;
    emit actionQueryChanged();
    recomputeActions();
}

void Backend::setSelectedIndex(int idx) {
    if (m_filtered.isEmpty())
        return;
    const int clamped = std::clamp(idx, 0, static_cast<int>(m_filtered.size()) - 1);
    if (m_selected == clamped)
        return;
    m_selected = clamped;
    emit selectionChanged();
    recomputeActions();
}

void Backend::setActionSelectedIndex(int idx) {
    if (m_filteredActions.isEmpty())
        return;
    const int clamped = std::clamp(idx, 0, static_cast<int>(m_filteredActions.size()) - 1);
    if (m_actionSelected == clamped)
        return;
    m_actionSelected = clamped;
    emit selectionChanged();
}

QString Backend::selectedEntryId() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    return m_entries.at(m_filtered.at(m_selected)).id;
}

QString Backend::selectedEntryTitle() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    return m_entries.at(m_filtered.at(m_selected)).title;
}

void Backend::setLayerShell(bool on) {
    if (m_layerShell == on)
        return;
    m_layerShell = on;
    emit statusChanged();
}

void Backend::setPanelVisible(bool on) {
    if (m_panelVisible == on)
        return;
    m_panelVisible = on;
    emit panelVisibleChanged();
}

QString Backend::statsLine() const {
    return QStringLiteral(
               "backend=%1 layer_shell=%2 visible=%3 opens=%4 hides=%5 "
               "open_last_us=%6 open_med_us=%7 open_p95_us=%8 open_max_us=%9 "
               "keys=%10 key_last_us=%11 key_med_us=%12 key_p95_us=%13 key_max_us=%14")
        .arg(m_backendName)
        .arg(m_layerShell ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(m_panelVisible ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(m_openCount)
        .arg(m_hideCount)
        .arg(m_lastOpenUs)
        .arg(percentileUs(m_openSamplesUs, 50))
        .arg(percentileUs(m_openSamplesUs, 95))
        .arg(m_maxOpenUs)
        .arg(m_keyCount)
        .arg(m_lastKeyUs)
        .arg(percentileUs(m_keySamplesUs, 50))
        .arg(percentileUs(m_keySamplesUs, 95))
        .arg(m_maxKeyUs);
}

void Backend::recomputeFilter() {
    const QString prevId = selectedEntryId();
    const QString q = m_query.trimmed().toLower();

    struct Scored {
        int index;
        int score;
    };
    QVector<Scored> matches;
    matches.reserve(m_entries.size());
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries.at(i);
        const int sc = scoreText(e.title, e.subtitle, e.keywords, q);
        if (sc > 0)
            matches.push_back({i, sc});
    }
    std::stable_sort(matches.begin(), matches.end(), [](const Scored &a, const Scored &b) {
        return a.score > b.score;
    });

    m_filtered.clear();
    m_resultsVariant.clear();
    for (const Scored &m : matches) {
        m_filtered.push_back(m.index);
        const Entry &e = m_entries.at(m.index);
        m_resultsVariant.push_back(QVariantMap{
            {QStringLiteral("id"), e.id},
            {QStringLiteral("kind"), e.kind},
            {QStringLiteral("badge"), e.badge},
            {QStringLiteral("title"), e.title},
            {QStringLiteral("subtitle"), e.subtitle},
            {QStringLiteral("verb"), e.verb},
        });
    }

    if (m_filtered.isEmpty()) {
        m_selected = 0;
    } else {
        bool restored = false;
        if (!prevId.isEmpty() && !q.isEmpty()) {
            for (int pos = 0; pos < m_filtered.size(); ++pos) {
                if (m_entries.at(m_filtered.at(pos)).id == prevId) {
                    m_selected = pos;
                    restored = true;
                    break;
                }
            }
        }
        if (!restored && m_selected >= m_filtered.size())
            m_selected = 0;
    }

    emit resultsChanged();
    emit selectionChanged();
    recomputeActions();
}

void Backend::recomputeActions() {
    m_filteredActions.clear();
    m_actionsVariant.clear();

    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size()) {
        m_actionSelected = 0;
        emit actionsChanged();
        return;
    }

    const Entry &e = m_entries.at(m_filtered.at(m_selected));
    const QString q = m_actionQuery.trimmed().toLower();
    for (int i = 0; i < e.actions.size(); ++i) {
        const ItemAction &act = e.actions.at(i);
        if (scoreText(act.title, act.detail, act.id, q) > 0) {
            m_filteredActions.push_back(i);
            m_actionsVariant.push_back(QVariantMap{
                {QStringLiteral("id"), act.id},
                {QStringLiteral("title"), act.title},
                {QStringLiteral("detail"), act.detail},
                {QStringLiteral("shortcut"), act.shortcut},
            });
        }
    }

    if (m_filteredActions.isEmpty() || m_actionSelected >= m_filteredActions.size())
        m_actionSelected = 0;

    emit actionsChanged();
    emit selectionChanged();
}

void Backend::moveSelection(int delta) {
    if (m_actionsOpen) {
        const int n = static_cast<int>(m_filteredActions.size());
        if (n == 0)
            return;
        m_actionSelected = (m_actionSelected + delta % n + n) % n;
        emit selectionChanged();
    } else {
        const int n = static_cast<int>(m_filtered.size());
        if (n == 0)
            return;
        m_selected = (m_selected + delta % n + n) % n;
        emit selectionChanged();
        recomputeActions();
    }
}

void Backend::openActions() {
    if (m_filtered.isEmpty())
        return;
    m_actionsOpen = true;
    m_actionQuery.clear();
    m_actionSelected = 0;
    emit actionsOpenChanged();
    emit actionQueryChanged();
    recomputeActions();
}

void Backend::closeActions() {
    if (!m_actionsOpen)
        return;
    m_actionsOpen = false;
    m_actionQuery.clear();
    m_actionSelected = 0;
    emit actionsOpenChanged();
    emit actionQueryChanged();
    emit selectionChanged();
}

void Backend::toggleActions() {
    if (m_actionsOpen)
        closeActions();
    else
        openActions();
}

void Backend::clearActiveQuery() {
    if (m_actionsOpen)
        setActionQuery({});
    else
        setQuery({});
}

void Backend::backspaceWord() {
    if (m_actionsOpen)
        setActionQuery(popLastWord(m_actionQuery));
    else
        setQuery(popLastWord(m_query));
}

void Backend::appendNormalizedText(const QString &text) {
    QString normalized;
    normalized.reserve(text.size());
    for (QChar ch : text) {
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r') || ch == QLatin1Char('\t'))
            normalized.append(QLatin1Char(' '));
        else if (ch.unicode() >= 32)
            normalized.append(ch);
    }
    if (normalized.isEmpty())
        return;
    if (m_actionsOpen)
        setActionQuery(m_actionQuery + normalized);
    else
        setQuery(m_query + normalized);
}

void Backend::pasteClipboard() {
    if (auto *cb = QGuiApplication::clipboard())
        appendNormalizedText(cb->text());
}

void Backend::activate() {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return;
    const int eIdx = m_filtered.at(m_selected);
    const Entry entryCopy = m_entries.at(eIdx);

    if (m_actionsOpen) {
        if (m_filteredActions.isEmpty() || m_actionSelected < 0 || m_actionSelected >= m_filteredActions.size())
            return;
        const ItemAction act = entryCopy.actions.at(m_filteredActions.at(m_actionSelected));
        m_lastStatus = QStringLiteral("%1 · %2").arg(act.title, entryCopy.title);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entryCopy.id, act.id);
        if (entryCopy.id == QStringLiteral("omarchy:night-light") && act.id == QStringLiteral("toggle"))
            toggleNightLight();
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        emit dismissRequested();
        return;
    }

    if (entryCopy.id == QStringLiteral("omarchy:night-light"))
        toggleNightLight();
    m_lastStatus = QStringLiteral("%1 · %2").arg(entryCopy.verb, entryCopy.title);
    m_lastOutcome = QStringLiteral("%1:primary").arg(entryCopy.id);
    emit statusChanged();
    emit executed(m_lastOutcome);
    emit dismissRequested();
}

void Backend::activateIndex(int idx) {
    if (m_actionsOpen)
        setActionSelectedIndex(idx);
    else
        setSelectedIndex(idx);
    activate();
}

bool Backend::triggerActionShortcut(const QString &key) {
    if (!m_actionsOpen || m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return false;
    const QString k = key.trimmed();
    if (k.isEmpty())
        return false;
    const QString target = QStringLiteral("Alt+") + k;
    const Entry &e = m_entries.at(m_filtered.at(m_selected));
    for (int pos = 0; pos < m_filteredActions.size(); ++pos) {
        const ItemAction &act = e.actions.at(m_filteredActions.at(pos));
        if (act.shortcut.compare(target, Qt::CaseInsensitive) == 0) {
            setActionSelectedIndex(pos);
            activate();
            return true;
        }
    }
    // Also allow triggering a shortcut on the selected entry even if the filter hid it.
    for (int i = 0; i < e.actions.size(); ++i) {
        const ItemAction &act = e.actions.at(i);
        if (act.shortcut.compare(target, Qt::CaseInsensitive) == 0) {
            const QString eId = e.id;
            const QString eTitle = e.title;
            m_lastStatus = QStringLiteral("%1 · %2").arg(act.title, eTitle);
            m_lastOutcome = QStringLiteral("%1:%2").arg(eId, act.id);
            if (eId == QStringLiteral("omarchy:night-light") && act.id == QStringLiteral("toggle"))
                toggleNightLight();
            closeActions();
            emit statusChanged();
            emit executed(m_lastOutcome);
            emit dismissRequested();
            return true;
        }
    }
    return false;
}

void Backend::pressEscape() {
    if (m_actionsOpen) {
        closeActions();
        return;
    }
    m_lastOutcome = QStringLiteral("dismissed");
    emit statusChanged();
    emit dismissRequested();
}

void Backend::toggleNightLight() {
    m_nightLightOn = !m_nightLightOn;
    for (Entry &e : m_entries) {
        if (e.id == QStringLiteral("omarchy:night-light")) {
            e.subtitle = m_nightLightOn
                ? QStringLiteral("currently on · warm color temperature (4200K)")
                : QStringLiteral("currently off · warm color temperature");
            break;
        }
    }
    recomputeFilter();
}

void Backend::resetForOpen() {
    m_query.clear();
    m_actionQuery.clear();
    m_actionsOpen = false;
    m_selected = 0;
    m_actionSelected = 0;
    emit queryChanged();
    emit actionQueryChanged();
    emit actionsOpenChanged();
    recomputeFilter();
}

void Backend::markKeyEventStart() {
    m_pendingKeyStartNs = monotonicNs();
}

void Backend::recordOpenLatencyUs(quint64 us) {
    ++m_openCount;
    m_lastOpenUs = us;
    if (us > m_maxOpenUs)
        m_maxOpenUs = us;
    if (m_openSamplesUs.size() < 2048)
        m_openSamplesUs.push_back(us);
    emit statusChanged();
}

void Backend::recordHide() {
    ++m_hideCount;
    emit statusChanged();
}

void Backend::recordFrameRendered() {
    if (m_pendingKeyStartNs <= 0)
        return;
    const qint64 now = monotonicNs();
    const qint64 dt = now - m_pendingKeyStartNs;
    m_pendingKeyStartNs = 0;
    if (dt < 0)
        return;
    const quint64 us = static_cast<quint64>(dt / 1000);
    ++m_keyCount;
    m_lastKeyUs = us;
    if (us > m_maxKeyUs)
        m_maxKeyUs = us;
    if (m_keySamplesUs.size() < 4096)
        m_keySamplesUs.push_back(us);
    emit statusChanged();
}
