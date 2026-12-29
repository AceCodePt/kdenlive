/*
    SPDX-FileCopyrightText: 2026 Kdenlive contributors
    SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

class MainWindow;
class QAction;

/**
 * @brief Tracks Kdenlive's focus/state context and resolves context-specific key bindings.
 *
 * Global shortcuts remain owned by KXmlGui/KActionCollection. This manager overlays optional
 * per-context overrides on top of the logical global bindings while the corresponding context is
 * active. All persistence-facing code must suspend the manager first so temporary effective
 * shortcuts are never written as global shortcuts.
 */
class ContextShortcutManager : public QObject
{
    Q_OBJECT

public:
    struct Binding
    {
        QList<QKeySequence> sequences;
        bool disabled{false};

        bool isSet() const { return disabled || !sequences.isEmpty(); }
    };

    struct ContextInfo
    {
        QString id;
        QString label;
        QString pane;
        int specificity{0};
    };

    explicit ContextShortcutManager(MainWindow *window);
    ~ContextShortcutManager() override;

    /** @brief Load bindings, snapshot logical shortcuts and start tracking context. */
    void initialize();

    /** @brief Restore logical shortcuts and stop applying context overrides until resume(). */
    void suspend();
    /** @brief Re-enable context matching and apply the active context's overrides. */
    void resume();
    bool isSuspended() const { return m_suspended; }

    /** @brief Re-capture logical shortcuts after global shortcuts/schemes were edited. */
    void reloadLogicalShortcuts();

    /** @brief Recompute active contexts and apply effective shortcuts if needed. */
    void refreshContext();
    /** @brief Reconnect to the current timeline's controller/model state signals. */
    void connectCurrentTimeline();

    QList<ContextInfo> contexts() const { return m_contexts; }
    QStringList activeContexts() const;
    QString currentPane() const { return m_currentPane; }
    QString contextLabel(const QString &contextId) const;
    QString actionLabel(const QString &actionId) const;

    bool hasBinding(const QString &contextId, const QString &actionId) const;
    Binding binding(const QString &contextId, const QString &actionId) const;
    Binding defaultBinding(const QString &contextId, const QString &actionId) const;
    bool hasOverride(const QString &contextId, const QString &actionId) const;
    /** @brief Return the action id in the same context that already uses one of @p sequences, if any. */
    QString conflictForBinding(const QString &contextId, const QString &actionId, const QList<QKeySequence> &sequences) const;
    bool setBinding(const QString &contextId, const QString &actionId, const Binding &binding);
    void removeBinding(const QString &contextId, const QString &actionId);
    void clearContext(const QString &contextId);
    void clearAllBindings();

    void loadConfig();
    void saveConfig();
    /** @brief Apply global shortcut overrides from TOML on top of KXmlGui state. */
    void applyGlobalShortcuts();

    QList<QKeySequence> logicalShortcuts(const QString &actionId) const;
    QKeySequence logicalShortcut(const QString &actionId) const;
    QList<QAction *> configurableActions() const;

Q_SIGNALS:
    void bindingsChanged();
    void contextChanged();

private Q_SLOTS:
    void scheduleRefresh();

private:
    struct Snapshot
    {
        QString pane;
        bool contextActive{false};
        bool timelineHasSelection{false};
        bool timelineZoneDefined{false};
        int editMode{0};
        int activeTool{0};
        bool clipPlaying{false};
        bool projectPlaying{false};
        bool clipZoneDefined{false};
        bool projectZoneDefined{false};
        bool clipHasClip{false};
        bool clipFullscreen{false};
        bool projectFullscreen{false};
        bool captureActive{false};
        bool projectModified{false};
        bool projectBusy{false};
    };

    void buildContexts();
    void buildDefaultBindings();
    QHash<QString, Binding> effectiveBindings(const QString &contextId) const;
    void connectSignals();
    void captureLogicalShortcuts();
    void ensureLogicalSnapshot();
    void restoreLogicalShortcuts();
    void applyEffectiveShortcuts(const QStringList &active);
    QString paneForFocus() const;
    static QString normalizePaneName(const QString &name);
    Snapshot snapshot() const;
    bool matches(const ContextInfo &context, const Snapshot &state) const;
    int specificityFor(const QString &contextId) const;
    QString serializeBinding(const Binding &binding) const;
    Binding parseBinding(const QString &value) const;

    MainWindow *m_window{nullptr};
    QList<ContextInfo> m_contexts;
    QHash<QString, Binding> m_globalOverrides;
    QHash<QString, QHash<QString, Binding>> m_bindings;
    QHash<QString, QHash<QString, Binding>> m_defaultBindings;
    QHash<QString, QList<QKeySequence>> m_logical;
    QStringList m_active;
    QString m_currentPane;
    QTimer m_refreshTimer;
    QMetaObject::Connection m_zoneConnection;
    QMetaObject::Connection m_selectionConnection;
    QMetaObject::Connection m_editModeConnection;
    bool m_initialized{false};
    bool m_suspended{false};
    bool m_applying{false};
};
