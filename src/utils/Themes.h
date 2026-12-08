#ifndef THEMES_H
#define THEMES_H

#include <QString>
#include <QStringList>
#include <QVector>
#include <memory>

namespace Themes
{

// Check if a theme name indicates a dark theme
bool isDarkTheme( const QString& theme );

// A single selectable theme option. Every desktop environment offers exactly four: the DE's own
// stock look ("Default") and the ALG look ("ALG Theme"), each in a light and a dark variant.
struct ThemePreset
{
    QString id;  // "default-light" | "default-dark" | "alg-light" | "alg-dark"
    QString displayName;  // e.g. "Breeze Dark", "Qogir Light" - what the picker shows
    QString family;  // "Default" or "ALG Theme" - for grouping in the picker
    bool isDark = false;
    // Qt resource path of a screenshot, ":/previews/<desktop>-<id>.png". The file may be absent
    // (the theme page then draws a plain light/dark swatch): CMake compiles in whatever PNGs are
    // in assets/previews/.
    QString preview;
};

// What the desktop currently looks like, as far as the theme manager can tell.
struct CurrentTheme
{
    QString presetId;  // one of the ThemePreset ids, or empty if no preset matches
    bool dark = true;  // whether the current look is dark, even when no preset matches
    bool known = true;  // false if the configuration couldn't be read at all (dark is a guess)
};

// Outcome of one external command. ok is true only if it started, exited normally and with 0.
struct CommandResult
{
    bool ok = false;
    QString output;  // stdout, trimmed
    QString error;  // why it failed, for logs and messages; empty on success
};

// Runs `program` with `arguments` (no shell) and waits for it. Blocks, so call it from a worker
// thread, never the GUI thread.
[[nodiscard]] CommandResult runCommand( const QString& program, const QStringList& arguments, int timeoutMs = 30000 );

// Outcome of applying a preset. Every step is attempted even after one fails, so a single broken
// tool doesn't leave the rest of the look half-switched; failedStep names the first failure.
struct ApplyResult
{
    QString failedStep;  // translated, user-facing name of the first step that failed
    QString error;  // that step's error detail
    int failures = 0;

    // Records the outcome of one step. `optional` steps are logged but don't fail the result.
    void record( const QString& step, const CommandResult& result, bool optional = false );
    [[nodiscard]] bool ok() const { return failures == 0; }
};

// Abstract base class for theme managers. Concrete per-DE implementations live under
// src/utils/themes/ (kde.h, gnome.h, xfce.h) - this header only owns the shared interface and
// the factory below, so callers that just need to drive a ThemeManager don't have to pull in
// every DE's implementation details.
//
// Implementations hold no mutable state, so the const members below may run on a worker thread
// (they block on files and external commands; the theme page calls them via QtConcurrent).
class ThemeManager
{
public:
    virtual ~ThemeManager() = default;

    // The four presets this DE supports, in display order.
    virtual QVector< ThemePreset > availablePresets() const = 0;
    // The one-line note shown under the "ALG Themes" family, naming the cursor and icon themes
    // this DE's ALG presets apply (they differ per edition, e.g. GNOME uses Vimix cursors).
    virtual QString algThemeNote() const = 0;
    // Reads the desktop's live configuration. May block.
    [[nodiscard]] virtual CurrentTheme currentTheme() const = 0;
    // Applies every part of the preset. May block for several seconds.
    [[nodiscard]] virtual ApplyResult applyPreset( const QString& id ) const = 0;

    [[nodiscard]] QString currentPresetId() const { return currentTheme().presetId; }
};

// Factory function to get appropriate theme manager
std::unique_ptr< ThemeManager > getThemeManager( const QString& desktopEnv );

}  // namespace Themes

#endif  // THEMES_H
