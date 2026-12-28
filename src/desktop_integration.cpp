#include "desktop_integration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString escapePercent(const QString &arg) {
    QString out;
    out.reserve(arg.size());
    for (QChar ch : arg) {
        if (ch == QLatin1Char('%'))
            out += QStringLiteral("%%");
        else
            out += ch;
    }
    return out;
}

bool isValidExecutablePath(const QString &path) {
    return !path.isEmpty() && QDir::isAbsolutePath(path) &&
           !path.contains(QLatin1Char('\n')) && !path.contains(QLatin1Char('\r'));
}

// Desktop Entry Exec= quoting: leave plain paths unquoted, quote when reserved chars appear.
QString quoteDesktopExecArg(const QString &arg) {
    const QString escaped = escapePercent(arg);
    const QString reserved = QStringLiteral(" \t\n\"'\\><~|&;$*?#()`");
    bool needsQuotes = false;
    for (QChar ch : escaped) {
        if (reserved.contains(ch)) {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes)
        return escaped;

    QString out;
    out.reserve(escaped.size() + 2);
    out += QLatin1Char('"');
    for (QChar ch : escaped) {
        if (ch == QLatin1Char('"') || ch == QLatin1Char('`') ||
            ch == QLatin1Char('$') || ch == QLatin1Char('\\')) {
            out += QLatin1Char('\\');
        }
        out += ch;
    }
    out += QLatin1Char('"');
    return out;
}

QString luaEscape(const QString &raw) {
    QString out;
    out.reserve(raw.size() + 8);
    for (QChar ch : raw) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"'))
            out.append(QLatin1Char('\\'));
        out.append(ch);
    }
    return out;
}

QString indentationOf(const QString &line) {
    int i = 0;
    while (i < line.size() && (line.at(i) == QLatin1Char(' ') || line.at(i) == QLatin1Char('\t')))
        ++i;
    return line.left(i);
}

bool isCommentLine(const QString &line) {
    return line.trimmed().startsWith(QLatin1String("--"));
}

QString canonicalKey(const QString &rawKey) {
    const QString k = rawKey.trimmed();
    const QString upper = k.toUpper();
    static const QStringList named = {
        QStringLiteral("SPACE"), QStringLiteral("RETURN"), QStringLiteral("TAB"),
        QStringLiteral("BACKSPACE"), QStringLiteral("DELETE"), QStringLiteral("ESCAPE"),
        QStringLiteral("HOME"), QStringLiteral("END"), QStringLiteral("PAGEUP"),
        QStringLiteral("PAGEDOWN"), QStringLiteral("UP"), QStringLiteral("DOWN"),
        QStringLiteral("LEFT"), QStringLiteral("RIGHT"), QStringLiteral("INSERT"),
        QStringLiteral("PRINT"), QStringLiteral("PAUSE"), QStringLiteral("MENU"),
        QStringLiteral("XF86AUDIOPLAY"),
    };
    if (named.contains(upper))
        return upper;
    if (upper.startsWith(QLatin1String("F")) && upper.mid(1).toInt() >= 1 && upper.mid(1).toInt() <= 35)
        return upper;
    // Hyprland's xkb keysym names for punctuation are lowercase.
    static const QStringList punctuation = {
        QStringLiteral("comma"), QStringLiteral("period"), QStringLiteral("slash"),
        QStringLiteral("semicolon"), QStringLiteral("apostrophe"), QStringLiteral("backslash"),
        QStringLiteral("minus"), QStringLiteral("equal"), QStringLiteral("bracketleft"),
        QStringLiteral("bracketright"), QStringLiteral("grave"),
    };
    if (punctuation.contains(k.toLower()))
        return k.toLower();
    if (upper.size() == 1 && ((upper.at(0) >= QLatin1Char('A') && upper.at(0) <= QLatin1Char('Z')) ||
                              (upper.at(0) >= QLatin1Char('0') && upper.at(0) <= QLatin1Char('9'))))
        return upper;
    return {};
}

QString modifierName(const QString &token, bool *ok) {
    const QString u = token.trimmed().toUpper();
    if (ok)
        *ok = true;
    if (u == QLatin1String("SUPER") || u == QLatin1String("META") || u == QLatin1String("WIN"))
        return QStringLiteral("SUPER");
    if (u == QLatin1String("CTRL") || u == QLatin1String("CONTROL"))
        return QStringLiteral("CTRL");
    if (u == QLatin1String("SHIFT"))
        return QStringLiteral("SHIFT");
    if (u == QLatin1String("ALT") || u == QLatin1String("OPTION"))
        return QStringLiteral("ALT");
    if (ok)
        *ok = false;
    return {};
}

QString keyForQtKey(int key, const QString &text) {
    switch (key) {
    case Qt::Key_Space: return QStringLiteral("SPACE");
    case Qt::Key_Return:
    case Qt::Key_Enter: return QStringLiteral("RETURN");
    case Qt::Key_Tab: return QStringLiteral("TAB");
    case Qt::Key_Backspace: return QStringLiteral("BACKSPACE");
    case Qt::Key_Delete: return QStringLiteral("DELETE");
    case Qt::Key_Escape: return QStringLiteral("ESCAPE");
    case Qt::Key_Home: return QStringLiteral("HOME");
    case Qt::Key_End: return QStringLiteral("END");
    case Qt::Key_PageUp: return QStringLiteral("PAGEUP");
    case Qt::Key_PageDown: return QStringLiteral("PAGEDOWN");
    case Qt::Key_Up: return QStringLiteral("UP");
    case Qt::Key_Down: return QStringLiteral("DOWN");
    case Qt::Key_Left: return QStringLiteral("LEFT");
    case Qt::Key_Right: return QStringLiteral("RIGHT");
    case Qt::Key_Insert: return QStringLiteral("INSERT");
    case Qt::Key_Print: return QStringLiteral("PRINT");
    case Qt::Key_Comma:
    case Qt::Key_Less: return QStringLiteral("comma");
    case Qt::Key_Period:
    case Qt::Key_Greater: return QStringLiteral("period");
    case Qt::Key_Slash:
    case Qt::Key_Question: return QStringLiteral("slash");
    case Qt::Key_Semicolon:
    case Qt::Key_Colon: return QStringLiteral("semicolon");
    case Qt::Key_Apostrophe:
    case Qt::Key_QuoteDbl: return QStringLiteral("apostrophe");
    case Qt::Key_Backslash:
    case Qt::Key_Bar: return QStringLiteral("backslash");
    case Qt::Key_Minus:
    case Qt::Key_Underscore: return QStringLiteral("minus");
    case Qt::Key_Equal:
    case Qt::Key_Plus: return QStringLiteral("equal");
    case Qt::Key_BracketLeft:
    case Qt::Key_BraceLeft: return QStringLiteral("bracketleft");
    case Qt::Key_BracketRight:
    case Qt::Key_BraceRight: return QStringLiteral("bracketright");
    case Qt::Key_QuoteLeft:
    case Qt::Key_AsciiTilde: return QStringLiteral("grave");
    case Qt::Key_Exclam: return QStringLiteral("1");
    case Qt::Key_At: return QStringLiteral("2");
    case Qt::Key_NumberSign: return QStringLiteral("3");
    case Qt::Key_Dollar: return QStringLiteral("4");
    case Qt::Key_Percent: return QStringLiteral("5");
    case Qt::Key_AsciiCircum: return QStringLiteral("6");
    case Qt::Key_Ampersand: return QStringLiteral("7");
    case Qt::Key_Asterisk: return QStringLiteral("8");
    case Qt::Key_ParenLeft: return QStringLiteral("9");
    case Qt::Key_ParenRight: return QStringLiteral("0");
    default:
        break;
    }
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return QString(QChar(QLatin1Char('A').unicode() + (key - Qt::Key_A)));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return QString(QChar(QLatin1Char('0').unicode() + (key - Qt::Key_0)));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    Q_UNUSED(text);
    return {};
}

bool isModifierQtKey(int key) {
    switch (key) {
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_Hyper_L:
    case Qt::Key_Hyper_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
        return true;
    default:
        return false;
    }
}

QString comboKeyForCompare(const QString &combo) {
    return combo.toUpper();
}

bool tinySpotBindMatch(const QRegularExpressionMatch &m) {
    const QString label = m.captured(2);
    if (label.compare(QStringLiteral("TinySpot"), Qt::CaseInsensitive) == 0)
        return true;
    const QString command = m.captured(3);
    return command.contains(QStringLiteral("tinyspot"), Qt::CaseInsensitive) &&
           command.contains(QStringLiteral("toggle"), Qt::CaseInsensitive);
}

QRegularExpression bindRegex() {
    return QRegularExpression(
        QStringLiteral("(?<![\\w.])(?:(?:o|hl)\\.(?:re)?bind)\\s*\\(\\s*\"([^\"]+)\"\\s*,\\s*(?:\"([^\"]*)\"|nil)\\s*,\\s*\"((?:[^\"\\\\]|\\\\.)*)\""));
}

} // namespace

DesktopIntegration::DesktopIntegration(QObject *parent)
    : QObject(parent) {
    refresh();
}

void DesktopIntegration::setConfigDirForTest(const QString &dir) {
    m_configDir = dir;
    refresh();
}

void DesktopIntegration::setBinaryPathForTest(const QString &path) {
    m_binaryPathOverride = path;
}

void DesktopIntegration::setSkipHyprctlForTest(bool skip) {
    m_skipHyprctlForTest = skip;
}

QString DesktopIntegration::configDir() const {
    if (!m_configDir.isEmpty())
        return m_configDir;
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = xdg.isEmpty() ? (QDir::homePath() + QStringLiteral("/.config")) : xdg;
    return QDir::cleanPath(base + QStringLiteral("/hypr"));
}

QString DesktopIntegration::bindingsPath() const {
    return configDir() + QStringLiteral("/bindings.lua");
}

QString DesktopIntegration::autostartPath() const {
    return configDir() + QStringLiteral("/autostart.lua");
}

QString DesktopIntegration::xdgAutostartPath() const {
    QString base;
    if (!m_configDir.isEmpty()) {
        const QFileInfo fi(m_configDir);
        base = fi.fileName() == QStringLiteral("hypr") ? fi.absolutePath() : m_configDir;
    } else {
        const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
        base = xdg.isEmpty() ? (QDir::homePath() + QStringLiteral("/.config")) : xdg;
    }
    return QDir::cleanPath(base + QStringLiteral("/autostart/tinyspot.desktop"));
}

QString DesktopIntegration::binaryPath() const {
    if (!m_binaryPathOverride.isEmpty())
        return m_binaryPathOverride;
    const QString app = QCoreApplication::applicationFilePath();
    return app.isEmpty() ? QStringLiteral("tinyspot") : app;
}

QString DesktopIntegration::shortcutDisplay() const {
    return displayCombo(m_shortcut);
}

void DesktopIntegration::setLastError(const QString &msg) {
    if (m_lastError == msg)
        return;
    m_lastError = msg;
    emit lastErrorChanged();
}

void DesktopIntegration::refreshAvailability() {
    const bool hasLuaAutostart = QFileInfo::exists(autostartPath());
    const bool usingXdg = !hasLuaAutostart;
    if (m_usingXdgAutostart != usingXdg) {
        m_usingXdgAutostart = usingXdg;
        emit usingXdgAutostartChanged();
    }
    const bool autostartAvail = hasLuaAutostart || !xdgAutostartPath().isEmpty();
    if (m_autostartAvailable != autostartAvail) {
        m_autostartAvailable = autostartAvail;
        emit autostartAvailableChanged();
    }
    const bool avail = QFileInfo::exists(bindingsPath()) || hasLuaAutostart;
    if (m_available == avail)
        return;
    m_available = avail;
    emit availableChanged();
}

void DesktopIntegration::refresh() {
    refreshAvailability();

    QString shortcut;
    QFile bindings(bindingsPath());
    if (bindings.open(QIODevice::ReadOnly))
        shortcut = shortcutFromBindingsLua(QString::fromUtf8(bindings.readAll()));
    if (shortcut != m_shortcut) {
        m_shortcut = shortcut;
        emit shortcutChanged();
    }

    bool launch = false;
    if (!m_usingXdgAutostart) {
        QFile autostart(autostartPath());
        if (autostart.open(QIODevice::ReadOnly))
            launch = autostartEnabledInLua(QString::fromUtf8(autostart.readAll()));
    } else {
        QFile desktop(xdgAutostartPath());
        if (desktop.open(QIODevice::ReadOnly))
            launch = autostartEnabledInDesktopEntry(QString::fromUtf8(desktop.readAll()));
    }
    if (launch != m_launchAtLogin) {
        m_launchAtLogin = launch;
        emit launchAtLoginChanged();
    }
}

bool DesktopIntegration::writeFileAtomic(const QString &path, const QByteArray &data, QString *errorOut) const {
    const QFileInfo fi(path);
    if (!fi.exists()) {
        if (errorOut)
            *errorOut = QStringLiteral("Configuration file not found: %1").arg(path);
        return false;
    }
    const QFileDevice::Permissions perms = QFile::permissions(path);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not open %1 for writing: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        if (errorOut)
            *errorOut = QStringLiteral("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    if (!file.commit()) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not save %1: %2").arg(path, file.errorString());
        return false;
    }
    QFile::setPermissions(path, perms);
    return true;
}

QString DesktopIntegration::normalizeCombo(const QString &raw, bool *ok) {
    if (ok)
        *ok = false;
    const QString input = raw.trimmed();
    if (input.isEmpty())
        return {};

    QStringList rawMods;
    QString rawKey;
    const qsizetype plus = input.lastIndexOf(QLatin1Char('+'));
    if (plus >= 0) {
        QString left = input.left(plus).trimmed();
        rawKey = input.mid(plus + 1).trimmed();
        left.replace(QLatin1Char('+'), QLatin1Char(' '));
        rawMods = left.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    } else {
        const QStringList tokens = input.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (tokens.size() < 2)
            return {};
        rawMods = tokens;
        rawKey = rawMods.takeLast();
    }
    if (rawMods.isEmpty() || rawKey.isEmpty())
        return {};

    bool hasSuper = false, hasCtrl = false, hasShift = false, hasAlt = false;
    for (const QString &tok : rawMods) {
        bool modOk = false;
        const QString mod = modifierName(tok, &modOk);
        if (!modOk)
            return {};
        if (mod == QLatin1String("SUPER"))
            hasSuper = true;
        else if (mod == QLatin1String("CTRL"))
            hasCtrl = true;
        else if (mod == QLatin1String("SHIFT"))
            hasShift = true;
        else if (mod == QLatin1String("ALT"))
            hasAlt = true;
    }
    const QString key = canonicalKey(rawKey);
    if (key.isEmpty())
        return {};

    QStringList out;
    if (hasSuper)
        out << QStringLiteral("SUPER");
    if (hasCtrl)
        out << QStringLiteral("CTRL");
    if (hasShift)
        out << QStringLiteral("SHIFT");
    if (hasAlt)
        out << QStringLiteral("ALT");
    out << key;
    if (ok)
        *ok = true;
    return out.join(QStringLiteral(" + "));
}

QString DesktopIntegration::displayCombo(const QString &combo) {
    bool ok = false;
    const QString canonical = normalizeCombo(combo, &ok);
    if (!ok)
        return {};
    static const QHash<QString, QString> labels = {
        {QStringLiteral("SUPER"), QStringLiteral("Super")},
        {QStringLiteral("CTRL"), QStringLiteral("Ctrl")},
        {QStringLiteral("SHIFT"), QStringLiteral("Shift")},
        {QStringLiteral("ALT"), QStringLiteral("Alt")},
        {QStringLiteral("SPACE"), QStringLiteral("Space")},
        {QStringLiteral("RETURN"), QStringLiteral("Return")},
        {QStringLiteral("TAB"), QStringLiteral("Tab")},
        {QStringLiteral("BACKSPACE"), QStringLiteral("Backspace")},
        {QStringLiteral("DELETE"), QStringLiteral("Delete")},
        {QStringLiteral("ESCAPE"), QStringLiteral("Esc")},
        {QStringLiteral("HOME"), QStringLiteral("Home")},
        {QStringLiteral("END"), QStringLiteral("End")},
        {QStringLiteral("PAGEUP"), QStringLiteral("Page Up")},
        {QStringLiteral("PAGEDOWN"), QStringLiteral("Page Down")},
        {QStringLiteral("UP"), QStringLiteral("Up")},
        {QStringLiteral("DOWN"), QStringLiteral("Down")},
        {QStringLiteral("LEFT"), QStringLiteral("Left")},
        {QStringLiteral("RIGHT"), QStringLiteral("Right")},
        {QStringLiteral("comma"), QStringLiteral("Comma")},
        {QStringLiteral("period"), QStringLiteral("Period")},
        {QStringLiteral("slash"), QStringLiteral("Slash")},
        {QStringLiteral("semicolon"), QStringLiteral("Semicolon")},
        {QStringLiteral("apostrophe"), QStringLiteral("Apostrophe")},
        {QStringLiteral("backslash"), QStringLiteral("Backslash")},
        {QStringLiteral("minus"), QStringLiteral("Minus")},
        {QStringLiteral("equal"), QStringLiteral("Equal")},
        {QStringLiteral("bracketleft"), QStringLiteral("Bracket Left")},
        {QStringLiteral("bracketright"), QStringLiteral("Bracket Right")},
        {QStringLiteral("grave"), QStringLiteral("Grave")},
    };
    QStringList parts;
    for (const QString &tok : canonical.split(QStringLiteral(" + "))) {
        const auto it = labels.constFind(tok);
        if (it != labels.constEnd()) {
            parts << it.value();
        } else if (tok.size() == 1) {
            parts << tok;
        } else {
            parts << tok.left(1) + tok.mid(1).toLower();
        }
    }
    return parts.join(QStringLiteral(" + "));
}

QString DesktopIntegration::comboFromKeyEvent(int key, int modifiers, const QString &text) {
    const int mods = modifiers;
    QStringList out;
    if (mods & Qt::MetaModifier)
        out << QStringLiteral("SUPER");
    if (mods & Qt::ControlModifier)
        out << QStringLiteral("CTRL");
    if (mods & Qt::ShiftModifier)
        out << QStringLiteral("SHIFT");
    if (mods & Qt::AltModifier)
        out << QStringLiteral("ALT");
    if (out.isEmpty() || isModifierQtKey(key))
        return {};
    const QString keyName = keyForQtKey(key, text);
    if (keyName.isEmpty())
        return {};
    out << keyName;
    bool ok = false;
    const QString result = normalizeCombo(out.join(QStringLiteral(" + ")), &ok);
    return ok ? result : QString();
}

QString DesktopIntegration::shortcutCombo(int key, int modifiers, const QString &text) const {
    return comboFromKeyEvent(key, modifiers, text);
}

bool DesktopIntegration::isModifierKey(int key) const {
    return isModifierQtKey(key);
}

QString DesktopIntegration::shortcutFromBindingsLua(const QString &text) {
    const QRegularExpression re = bindRegex();
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (isCommentLine(line))
            continue;
        const QRegularExpressionMatch m = re.match(line);
        if (!m.hasMatch())
            continue;
        QString label = m.captured(2);
        const QString command = m.captured(3);
        const bool tiny = label.compare(QStringLiteral("TinySpot"), Qt::CaseInsensitive) == 0 ||
                          (command.contains(QStringLiteral("tinyspot"), Qt::CaseInsensitive) &&
                           command.contains(QStringLiteral("toggle"), Qt::CaseInsensitive));
        if (!tiny)
            continue;
        const QString combo = normalizeCombo(m.captured(1));
        if (!combo.isEmpty())
            return combo;
    }
    return {};
}

QString DesktopIntegration::ownerFromBindingsLua(const QString &text, const QString &combo) {
    bool ok = false;
    const QString target = comboKeyForCompare(normalizeCombo(combo, &ok));
    if (!ok)
        return {};
    const QRegularExpression re = bindRegex();
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (isCommentLine(line))
            continue;
        const QRegularExpressionMatch m = re.match(line);
        if (!m.hasMatch())
            continue;
        const QString ownerCombo = normalizeCombo(m.captured(1));
        if (comboKeyForCompare(ownerCombo) != target)
            continue;
        const QString label = m.captured(2).trimmed();
        const QString command = m.captured(3);
        if (label.compare(QStringLiteral("TinySpot"), Qt::CaseInsensitive) == 0 ||
            (command.contains(QStringLiteral("tinyspot"), Qt::CaseInsensitive) &&
             command.contains(QStringLiteral("toggle"), Qt::CaseInsensitive)))
            continue;
        return label.isEmpty() ? QStringLiteral("another shortcut") : label;
    }
    return {};
}

QString DesktopIntegration::ownerFromOmarchyPrint(const QString &output, const QString &combo) {
    bool ok = false;
    const QString target = comboKeyForCompare(normalizeCombo(combo, &ok));
    if (!ok)
        return {};
    for (const QString &rawLine : output.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        const qsizetype arrow = line.indexOf(QChar(0x2192));
        if (arrow < 0)
            continue;
        const QString left = line.left(arrow).trimmed();
        const QString right = line.mid(arrow + 1).trimmed();
        const QString parsed = normalizeCombo(left);
        if (parsed.isEmpty() || comboKeyForCompare(parsed) != target)
            continue;
        if (right.compare(QStringLiteral("TinySpot"), Qt::CaseInsensitive) == 0)
            continue;
        return right.isEmpty() ? QStringLiteral("another shortcut") : right;
    }
    return {};
}

bool DesktopIntegration::autostartEnabledInLua(const QString &text) {
    const QRegularExpression re(QStringLiteral("(?:o|hl)\\.launch_on_start\\s*\\(\\s*\"([^\"]*)\""));
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (isCommentLine(line))
            continue;
        const QRegularExpressionMatch m = re.match(line);
        if (m.hasMatch() && m.captured(1).contains(QStringLiteral("tinyspot"), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

QString DesktopIntegration::desktopEntry(const QString &executablePath) {
    QString out;
    out += QStringLiteral("[Desktop Entry]\n");
    out += QStringLiteral("Type=Application\n");
    out += QStringLiteral("Version=1.0\n");
    out += QStringLiteral("Name=TinySpot\n");
    out += QStringLiteral("Comment=Keyboard-first launcher and project switcher\n");
    out += QStringLiteral("Exec=") + quoteDesktopExecArg(executablePath) + QStringLiteral(" serve --start-hidden\n");
    out += QStringLiteral("Terminal=false\n");
    out += QStringLiteral("NoDisplay=true\n");
    out += QStringLiteral("X-GNOME-Autostart-enabled=true\n");
    return out;
}

bool DesktopIntegration::autostartEnabledInDesktopEntry(const QString &text) {
    bool hasHeader = false;
    bool hasExec = false;
    for (const QString &rawLine : text.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line == QLatin1String("[Desktop Entry]")) {
            hasHeader = true;
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed().toLower();
        const QString val = line.mid(eq + 1).trimmed().toLower();
        if (key == QLatin1String("hidden") && val == QLatin1String("true"))
            return false;
        if (key == QLatin1String("x-gnome-autostart-enabled") && val == QLatin1String("false"))
            return false;
        if (key == QLatin1String("exec") && !val.isEmpty())
            hasExec = true;
    }
    return hasHeader && hasExec;
}

QString DesktopIntegration::updateShortcutInLua(const QString &text,
                                                const QString &rawCombo,
                                                const QString &binaryPath,
                                                bool *changed) {
    if (changed)
        *changed = false;
    bool ok = false;
    const QString combo = normalizeCombo(rawCombo, &ok);
    if (!ok)
        return text;
    const QRegularExpression re = bindRegex();
    QStringList lines = text.split(QLatin1Char('\n'));
    bool replaced = false;
    for (QString &line : lines) {
        if (isCommentLine(line))
            continue;
        const QRegularExpressionMatch m = re.match(line);
        if (!m.hasMatch() || !tinySpotBindMatch(m))
            continue;
        const QString indent = indentationOf(line);
        QString command = m.captured(3);
        const QString newLine = indent +
            QStringLiteral("o.rebind(\"%1\", \"TinySpot\", \"%2\")").arg(combo, command);
        if (line != newLine) {
            line = newLine;
            if (changed)
                *changed = true;
        }
        replaced = true;
    }
    if (!replaced) {
        QString out = lines.join(QLatin1Char('\n'));
        if (!out.isEmpty() && !out.endsWith(QLatin1Char('\n')))
            out += QLatin1Char('\n');
        if (!out.isEmpty())
            out += QLatin1Char('\n');
        out += QStringLiteral("-- Added by TinySpot\n");
        out += QStringLiteral("o.rebind(\"%1\", \"TinySpot\", \"%2 toggle\")\n")
                   .arg(combo, luaEscape(binaryPath));
        if (changed)
            *changed = true;
        return out;
    }
    return lines.join(QLatin1Char('\n'));
}

QString DesktopIntegration::setLaunchAtLoginInLua(const QString &text,
                                                  bool on,
                                                  const QString &binaryPath,
                                                  bool *changed) {
    if (changed)
        *changed = false;
    const QRegularExpression re(QStringLiteral("(?:o|hl)\\.launch_on_start\\s*\\(\\s*\"([^\"]*)\""));
    static const QString disabledMarker = QStringLiteral("-- TinySpot launch at login disabled");
    const QStringList lines = text.split(QLatin1Char('\n'));
    bool foundEnabled = false;
    bool foundDisabled = false;
    QStringList out;
    for (const QString &line : lines) {
        bool tinySpotLine = false;
        if (!isCommentLine(line)) {
            const QRegularExpressionMatch m = re.match(line);
            if (m.hasMatch() && m.captured(1).contains(QStringLiteral("tinyspot"), Qt::CaseInsensitive))
                tinySpotLine = true;
        }
        if (tinySpotLine) {
            foundEnabled = true;
            if (on)
                out << line;
            continue;
        }
        if (line.trimmed() == disabledMarker) {
            foundDisabled = true;
            if (!on && out.filter(disabledMarker).isEmpty())
                out << line;
            continue;
        }
        out << line;
    }

    QString result = out.join(QLatin1Char('\n'));
    if (on) {
        if (!foundEnabled) {
            if (!result.isEmpty() && !result.endsWith(QLatin1Char('\n')))
                result += QLatin1Char('\n');
            if (!result.isEmpty())
                result += QLatin1Char('\n');
            result += QStringLiteral("-- Added by TinySpot\n");
            result += QStringLiteral("o.launch_on_start(\"%1 serve --start-hidden\")\n")
                          .arg(luaEscape(binaryPath));
        } else if (result != text) {
            // Removed a stale disabled marker while the launch line stays active.
        }
    } else if (foundEnabled && !foundDisabled) {
        if (!result.isEmpty() && !result.endsWith(QLatin1Char('\n')))
            result += QLatin1Char('\n');
        result += disabledMarker + QLatin1Char('\n');
    }
    if (result != text && changed)
        *changed = true;
    return result;
}

int DesktopIntegration::hyprlandModMask(const QString &combo) {
    bool ok = false;
    const QString canonical = normalizeCombo(combo, &ok);
    if (!ok)
        return 0;
    int mask = 0;
    for (const QString &tok : canonical.split(QStringLiteral(" + "))) {
        if (tok == QLatin1String("SHIFT"))
            mask |= 1;
        else if (tok == QLatin1String("CTRL"))
            mask |= 4;
        else if (tok == QLatin1String("ALT"))
            mask |= 8;
        else if (tok == QLatin1String("SUPER"))
            mask |= 64;
    }
    return mask;
}

bool DesktopIntegration::hyprlandBindsContain(const QByteArray &json, const QString &combo) {
    bool ok = false;
    const QString canonical = normalizeCombo(combo, &ok);
    if (!ok)
        return false;
    const QStringList parts = canonical.split(QStringLiteral(" + "));
    const QString key = parts.isEmpty() ? QString() : parts.last();
    const int expectedMask = hyprlandModMask(canonical);
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray())
        return false;
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject obj = v.toObject();
        const QString bKey = obj.value(QStringLiteral("key")).toString();
        if (bKey.compare(key, Qt::CaseInsensitive) != 0)
            continue;
        const int mask = obj.value(QStringLiteral("modmask")).toInt();
        if ((mask & 0x4D) != expectedMask)
            continue;
        const QString desc = obj.value(QStringLiteral("description")).toString();
        const QString arg = obj.value(QStringLiteral("arg")).toString();
        if (desc.compare(QStringLiteral("TinySpot"), Qt::CaseInsensitive) == 0 ||
            arg.contains(QStringLiteral("tinyspot"), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

bool DesktopIntegration::runHyprctl(const QStringList &args, QByteArray *out, QString *errorOut, int timeoutMs) const {
    QProcess proc;
    proc.start(QStringLiteral("hyprctl"), args, QIODevice::ReadOnly);
    if (!proc.waitForStarted(500)) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not start hyprctl");
        return false;
    }
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(300);
        if (errorOut)
            *errorOut = QStringLiteral("hyprctl timed out");
        return false;
    }
    if (out)
        *out = proc.readAllStandardOutput();
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        if (errorOut) {
            const QString stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            *errorOut = stderrText.isEmpty() ? QStringLiteral("hyprctl failed") : stderrText;
        }
        return false;
    }
    return true;
}

bool DesktopIntegration::hyprctlAvailable() const {
    if (m_skipHyprctlForTest)
        return false;
    return !qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE").isEmpty() &&
           !QStandardPaths::findExecutable(QStringLiteral("hyprctl")).isEmpty();
}

QString DesktopIntegration::ownerViaOmarchy(const QString &combo) const {
    if (m_skipHyprctlForTest)
        return {};
    const QString omarchy = QStandardPaths::findExecutable(QStringLiteral("omarchy"));
    if (omarchy.isEmpty())
        return {};
    QProcess proc;
    proc.start(omarchy, {QStringLiteral("menu"), QStringLiteral("keybindings"), QStringLiteral("--print")},
               QIODevice::ReadOnly);
    if (!proc.waitForStarted(400))
        return {};
    if (!proc.waitForFinished(700)) {
        proc.kill();
        proc.waitForFinished(200);
        return {};
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
        return {};
    return ownerFromOmarchyPrint(QString::fromUtf8(proc.readAllStandardOutput()), combo);
}

QString DesktopIntegration::shortcutOwner(const QString &rawCombo) const {
    bool ok = false;
    const QString combo = normalizeCombo(rawCombo, &ok);
    if (!ok)
        return {};
    if (combo == QLatin1String("SUPER + SPACE"))
        return QStringLiteral("Omarchy menu");

    const QString omarchyOwner = ownerViaOmarchy(combo);
    if (!omarchyOwner.isEmpty())
        return omarchyOwner;

    QDir dir(configDir());
    if (dir.exists()) {
        const QStringList files = dir.entryList({QStringLiteral("*.lua")}, QDir::Files, QDir::Name);
        for (const QString &name : files) {
            QFile f(dir.filePath(name));
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const QString owner = ownerFromBindingsLua(QString::fromUtf8(f.readAll()), combo);
            if (!owner.isEmpty())
                return owner;
        }
    }
    return {};
}

bool DesktopIntegration::reloadHyprland(QString *errorOut) const {
    return runHyprctl({QStringLiteral("reload")}, nullptr, errorOut);
}

bool DesktopIntegration::verifyHyprlandBind(const QString &combo, QString *errorOut) const {
    QByteArray out;
    QString err;
    if (!runHyprctl({QStringLiteral("-j"), QStringLiteral("binds")}, &out, &err)) {
        if (errorOut)
            *errorOut = err.isEmpty() ? QStringLiteral("Could not verify Hyprland keybindings") : err;
        return false;
    }
    if (!hyprlandBindsContain(out, combo)) {
        if (errorOut)
            *errorOut = QStringLiteral("Hyprland did not load the new shortcut");
        return false;
    }
    return true;
}

bool DesktopIntegration::applyShortcut(const QString &rawCombo) {
    bool ok = false;
    const QString combo = normalizeCombo(rawCombo, &ok);
    if (!ok) {
        setLastError(QStringLiteral("Choose a modifier plus a key"));
        return false;
    }
    const QString owner = shortcutOwner(combo);
    if (!owner.isEmpty() && owner.compare(QStringLiteral("TinySpot"), Qt::CaseInsensitive) != 0) {
        setLastError(QStringLiteral("%1 is already used by %2").arg(displayCombo(combo), owner));
        return false;
    }

    QFile file(bindingsPath());
    if (!file.exists()) {
        setLastError(QStringLiteral("Omarchy Hyprland bindings.lua was not found"));
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setLastError(QStringLiteral("Could not read %1").arg(bindingsPath()));
        return false;
    }
    const QString original = QString::fromUtf8(file.readAll());
    file.close();

    if (m_shortcut == combo && shortcutFromBindingsLua(original) == combo) {
        setLastError({});
        return true;
    }

    bool changed = false;
    const QString updated = updateShortcutInLua(original, combo, binaryPath(), &changed);
    if (changed) {
        QString writeErr;
        if (!writeFileAtomic(bindingsPath(), updated.toUtf8(), &writeErr)) {
            setLastError(writeErr);
            return false;
        }
        if (hyprctlAvailable()) {
            QString hyprErr;
            bool liveOk = reloadHyprland(&hyprErr);
            if (liveOk)
                liveOk = verifyHyprlandBind(combo, &hyprErr);
            if (!liveOk) {
                QString restoreErr;
                if (!writeFileAtomic(bindingsPath(), original.toUtf8(), &restoreErr)) {
                    setLastError(QStringLiteral("%1; could not restore the previous shortcut (%2)")
                                     .arg(hyprErr, restoreErr));
                    return false;
                }
                QString reloadErr;
                reloadHyprland(&reloadErr);
                setLastError(QStringLiteral("%1; previous shortcut restored").arg(hyprErr));
                return false;
            }
        }
    }

    m_shortcut = combo;
    setLastError({});
    emit shortcutChanged();
    return true;
}

bool DesktopIntegration::writeXdgAutostart(bool on, QString *errorOut) const {
    const QString path = xdgAutostartPath();
    if (!on) {
        if (!QFileInfo::exists(path))
            return true;
        if (!QFile::remove(path)) {
            if (errorOut)
                *errorOut = QStringLiteral("Could not remove autostart entry: %1").arg(path);
            return false;
        }
        return true;
    }

    const QString exe = binaryPath();
    if (!isValidExecutablePath(exe)) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid executable path for autostart entry");
        return false;
    }

    const QString parentDir = QFileInfo(path).absolutePath();
    if (!parentDir.isEmpty() && !QDir().mkpath(parentDir)) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not create autostart directory: %1").arg(parentDir);
        return false;
    }

    const QByteArray payload = desktopEntry(exe).toUtf8();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not write autostart entry %1: %2").arg(path, file.errorString());
        return false;
    }

    constexpr QFileDevice::Permissions ownerOnly =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    file.setPermissions(ownerOnly);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        if (errorOut)
            *errorOut = QStringLiteral("Could not write autostart entry %1: %2").arg(path, file.errorString());
        return false;
    }
    if (!file.commit()) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not save autostart entry %1: %2").arg(path, file.errorString());
        return false;
    }
    QFile::setPermissions(path, ownerOnly);
    return true;
}

bool DesktopIntegration::setLaunchAtLogin(bool on) {
    const bool hasLuaAutostart = QFileInfo::exists(autostartPath());
    if (m_usingXdgAutostart != !hasLuaAutostart) {
        m_usingXdgAutostart = !hasLuaAutostart;
        emit usingXdgAutostartChanged();
    }

    if (hasLuaAutostart) {
        QFile file(autostartPath());
        if (!file.open(QIODevice::ReadOnly)) {
            setLastError(QStringLiteral("Could not read %1").arg(autostartPath()));
            return false;
        }
        const QString original = QString::fromUtf8(file.readAll());
        file.close();

        bool changed = false;
        const QString updated = setLaunchAtLoginInLua(original, on, binaryPath(), &changed);
        if (changed) {
            QString writeErr;
            if (!writeFileAtomic(autostartPath(), updated.toUtf8(), &writeErr)) {
                setLastError(writeErr);
                return false;
            }
        }
    } else {
        QString writeErr;
        if (!writeXdgAutostart(on, &writeErr)) {
            setLastError(writeErr);
            return false;
        }
    }

    if (m_launchAtLogin != on) {
        m_launchAtLogin = on;
        emit launchAtLoginChanged();
    }
    setLastError({});
    return true;
}
