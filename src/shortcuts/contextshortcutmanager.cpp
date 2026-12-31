/*
    SPDX-FileCopyrightText: 2026 Kdenlive contributors
    SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "contextshortcutmanager.h"

#include "capture/mediacapture.h"
#include "core.h"
#include "doc/kdenlivedoc.h"
#include "mainwindow.h"
#include "monitor/monitor.h"
#include "monitor/monitormanager.h"
#include "monitor/monitorproxy.h"
#include "timeline2/model/timelinemodel.hpp"
#include "timeline2/view/timelinecontroller.h"
#include "timeline2/view/timelinetabs.hpp"
#include "timeline2/view/timelinewidget.h"

#include <KActionCollection>
#include <KLocalizedString>

#include <toml++/toml.hpp>

#include <kddockwidgets/core/DockRegistry.h>
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/qtwidgets/views/DockWidget.h>

#include <QAction>
#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <sstream>

namespace {
constexpr int kPaneSpecificity = 20;
constexpr int kPaneStateSpecificity = 30;
constexpr int kGlobalStateSpecificity = 10;

QString contextShortcutPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/kdenlive/shortcuts.toml");
}

QString legacyContextShortcutPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/contextshortcuts.toml");
}

QList<QKeySequence> bindingSequences(const ContextShortcutManager::Binding &binding)
{
    if (binding.disabled) {
        return {};
    }
    return binding.sequences;
}
} // namespace

ContextShortcutManager::ContextShortcutManager(MainWindow *window)
    : QObject(window)
    , m_window(window)
{
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(0);
    connect(&m_refreshTimer, &QTimer::timeout, this, &ContextShortcutManager::refreshContext);
}

ContextShortcutManager::~ContextShortcutManager()
{
    suspend();
}

void ContextShortcutManager::scheduleRefresh()
{
    if (m_initialized && !m_refreshTimer.isActive()) {
        m_refreshTimer.start();
    }
}

void ContextShortcutManager::initialize()
{
    buildContexts();
    buildDefaultBindings();
    loadConfig();
    applyGlobalShortcuts();
    captureLogicalShortcuts();
    connectSignals();
    connectCurrentTimeline();
    m_initialized = true;
    refreshContext();
}

void ContextShortcutManager::applyGlobalShortcuts()
{
    if (!m_window) {
        return;
    }
    m_applying = true;
    const auto actions = m_window->actionCollection()->actions();
    for (QAction *action : actions) {
        if (!action || action->objectName().isEmpty()) {
            continue;
        }
        const auto it = m_globalOverrides.constFind(action->objectName());
        if (it == m_globalOverrides.constEnd() || !it.value().isSet()) {
            continue;
        }
        const QList<QKeySequence> sequences = bindingSequences(it.value());
        if (action->shortcuts() != sequences) {
            action->setShortcuts(sequences);
        }
    }
    m_applying = false;
}

void ContextShortcutManager::suspend()
{
    m_suspended = true;
    restoreLogicalShortcuts();
}

void ContextShortcutManager::resume()
{
    m_suspended = false;
    refreshContext();
}

void ContextShortcutManager::reloadLogicalShortcuts()
{
    m_logical.clear();
    captureLogicalShortcuts();
    if (!m_suspended) {
        applyEffectiveShortcuts(m_active);
    }
}

void ContextShortcutManager::captureLogicalShortcuts()
{
    if (!m_window) {
        return;
    }
    const auto actions = m_window->actionCollection()->actions();
    for (QAction *action : actions) {
        if (!action || action->objectName().isEmpty()) {
            continue;
        }
        m_logical.insert(action->objectName(), action->shortcuts());
    }
}

void ContextShortcutManager::ensureLogicalSnapshot()
{
    if (!m_window) {
        return;
    }
    const auto actions = m_window->actionCollection()->actions();
    for (QAction *action : actions) {
        if (!action || action->objectName().isEmpty()) {
            continue;
        }
        if (!m_logical.contains(action->objectName())) {
            m_logical.insert(action->objectName(), action->shortcuts());
        }
    }
}

void ContextShortcutManager::restoreLogicalShortcuts()
{
    if (!m_window) {
        return;
    }
    m_applying = true;
    const auto actions = m_window->actionCollection()->actions();
    for (QAction *action : actions) {
        if (!action || action->objectName().isEmpty()) {
            continue;
        }
        const auto it = m_logical.constFind(action->objectName());
        if (it == m_logical.constEnd()) {
            continue;
        }
        if (action->shortcuts() != it.value()) {
            action->setShortcuts(it.value());
        }
    }
    m_applying = false;
}

void ContextShortcutManager::buildContexts()
{
    auto addPane = [this](const QString &id, const QString &label) { m_contexts.append({id, label, id, kPaneSpecificity}); };
    auto addState = [this](const QString &id, const QString &label, const QString &pane, int specificity = kPaneStateSpecificity) {
        m_contexts.append({id, label, pane, specificity});
    };

    addPane(QStringLiteral("timeline"), i18n("Timeline"));
    addPane(QStringLiteral("project_bin"), i18n("Project Bin"));
    addPane(QStringLiteral("clipmonitor"), i18n("Clip Monitor"));
    addPane(QStringLiteral("projectmonitor"), i18n("Project Monitor"));
    addPane(QStringLiteral("effect_stack"), i18n("Effect Stack"));
    addPane(QStringLiteral("effect_list"), i18n("Effects"));
    addPane(QStringLiteral("transition_list"), i18n("Compositions"));
    addPane(QStringLiteral("mixer"), i18n("Audio Mixer"));
    addPane(QStringLiteral("markers"), i18n("Markers"));
    addPane(QStringLiteral("subtitles"), i18n("Subtitles"));
    addPane(QStringLiteral("textedit"), i18n("Speech Editor"));
    addPane(QStringLiteral("timeremap"), i18n("Time Remapping"));
    addPane(QStringLiteral("audiospectrum"), i18n("Audio Spectrum"));
    addPane(QStringLiteral("media_browser"), i18n("Media Browser"));
    addPane(QStringLiteral("onlineresources"), i18n("Online Resources"));
    addPane(QStringLiteral("undo_history"), i18n("Undo History"));
    addPane(QStringLiteral("clip_properties"), i18n("Clip Properties"));
    addPane(QStringLiteral("notes_widget"), i18n("Project Notes"));
    addPane(QStringLiteral("library"), i18n("Library"));
    addPane(QStringLiteral("vectorscope"), i18n("Vectorscope"));
    addPane(QStringLiteral("waveform"), i18n("Waveform"));
    addPane(QStringLiteral("rgb_parade"), i18n("RGB Parade"));
    addPane(QStringLiteral("histogram"), i18n("Histogram"));

    addState(QStringLiteral("timeline.selection"), i18n("Timeline — selection exists"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.zone"), i18n("Timeline — zone defined"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.edit.normal"), i18n("Timeline — normal edit mode"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.edit.overwrite"), i18n("Timeline — overwrite edit mode"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.edit.insert"), i18n("Timeline — insert edit mode"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.select"), i18n("Timeline — Select tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.razor"), i18n("Timeline — Razor tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.spacer"), i18n("Timeline — Spacer tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.ripple"), i18n("Timeline — Ripple tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.roll"), i18n("Timeline — Roll tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.slip"), i18n("Timeline — Slip tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.slide"), i18n("Timeline — Slide tool"), QStringLiteral("timeline"));
    addState(QStringLiteral("timeline.tool.multicam"), i18n("Timeline — Multicam tool"), QStringLiteral("timeline"));

    addState(QStringLiteral("clipmonitor.playing"), i18n("Clip Monitor — playing"), QStringLiteral("clipmonitor"));
    addState(QStringLiteral("projectmonitor.playing"), i18n("Project Monitor — playing"), QStringLiteral("projectmonitor"));
    addState(QStringLiteral("clipmonitor.zone"), i18n("Clip Monitor — zone defined"), QStringLiteral("clipmonitor"));
    addState(QStringLiteral("projectmonitor.zone"), i18n("Project Monitor — zone defined"), QStringLiteral("projectmonitor"));
    addState(QStringLiteral("clipmonitor.hasclip"), i18n("Clip Monitor — clip loaded"), QStringLiteral("clipmonitor"));
    addState(QStringLiteral("clipmonitor.fullscreen"), i18n("Clip Monitor — fullscreen"), QStringLiteral("clipmonitor"));
    addState(QStringLiteral("projectmonitor.fullscreen"), i18n("Project Monitor — fullscreen"), QStringLiteral("projectmonitor"));

    addState(QStringLiteral("capture.active"), i18n("Capture / recording active"), QStringLiteral("*"), kGlobalStateSpecificity);
    addState(QStringLiteral("project.modified"), i18n("Project modified"), QStringLiteral("*"), kGlobalStateSpecificity);
    addState(QStringLiteral("project.busy"), i18n("Project loading / closing"), QStringLiteral("*"), kGlobalStateSpecificity);
}

void ContextShortcutManager::buildDefaultBindings()
{
    m_defaultBindings.clear();
    const auto addDefault = [this](const QString &contextId, const QString &actionId, const QString &shortcut) {
        const Binding binding = parseBinding(shortcut);
        if (binding.isSet()) {
            m_defaultBindings[contextId].insert(actionId, binding);
        }
    };

    // Clip Monitor: Vim-style source clip in/out selection and immediate insert/overwrite
    // into the active sequence at the timeline playhead.
    addDefault(QStringLiteral("clipmonitor"), QStringLiteral("mark_in"), QStringLiteral("V"));
    addDefault(QStringLiteral("clipmonitor"), QStringLiteral("mark_out"), QStringLiteral("Y"));
    addDefault(QStringLiteral("clipmonitor"), QStringLiteral("insert_to_in_point"), QStringLiteral("P"));
    addDefault(QStringLiteral("clipmonitor"), QStringLiteral("overwrite_to_in_point"), QStringLiteral("Shift+P"));
    addDefault(QStringLiteral("clipmonitor"), QStringLiteral("remove_extract"), QStringLiteral("none"));
    addDefault(QStringLiteral("clipmonitor"), QStringLiteral("remove_lift"), QStringLiteral("none"));

    // Project Bin: while a clip is selected, P/Shift+P insert its current Clip Monitor zone
    // into the active sequence without leaving the bin.
    addDefault(QStringLiteral("project_bin"), QStringLiteral("insert_to_in_point"), QStringLiteral("P"));
    addDefault(QStringLiteral("project_bin"), QStringLiteral("overwrite_to_in_point"), QStringLiteral("Shift+P"));

    // Timeline and Project Monitor: P inserts the Clip Monitor zone at the playhead,
    // Shift+P overwrites with it. Timeline copy stays Vim-style; paste inherits Ctrl+V.
    for (const QString &contextId : {QStringLiteral("timeline"), QStringLiteral("projectmonitor")}) {
        addDefault(contextId, QStringLiteral("insert_to_in_point"), QStringLiteral("P"));
        addDefault(contextId, QStringLiteral("overwrite_to_in_point"), QStringLiteral("Shift+P"));
        // Timeline zoning is intentionally not part of the default keymap.
        addDefault(contextId, QStringLiteral("mark_in"), QStringLiteral("none"));
        addDefault(contextId, QStringLiteral("mark_out"), QStringLiteral("none"));
        addDefault(contextId, QStringLiteral("seek_zone_start"), QStringLiteral("none"));
        addDefault(contextId, QStringLiteral("seek_zone_end"), QStringLiteral("none"));
        addDefault(contextId, QStringLiteral("remove_extract"), QStringLiteral("none"));
        addDefault(contextId, QStringLiteral("remove_lift"), QStringLiteral("none"));
    }
    addDefault(QStringLiteral("timeline"), QStringLiteral("edit_copy"), QStringLiteral("Y"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("focus_track_above"), QStringLiteral("k"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("focus_track_below"), QStringLiteral("j"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("move_clip_up"), QStringLiteral("Shift+K"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("move_clip_down"), QStringLiteral("Shift+J"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("timeline_seek_clip_end"), QStringLiteral("E"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("timeline_seek_next_clip"), QStringLiteral("W"));
    addDefault(QStringLiteral("timeline"), QStringLiteral("timeline_seek_previous_clip"), QStringLiteral("B"));
}

QHash<QString, ContextShortcutManager::Binding> ContextShortcutManager::effectiveBindings(const QString &contextId) const
{
    QHash<QString, Binding> result = m_defaultBindings.value(contextId);
    const auto overrides = m_bindings.constFind(contextId);
    if (overrides != m_bindings.constEnd()) {
        for (auto it = overrides->constBegin(); it != overrides->constEnd(); ++it) {
            result.insert(it.key(), it.value());
        }
    }
    return result;
}

QString ContextShortcutManager::normalizePaneName(const QString &name)
{
    static const QRegularExpression secondaryBin(QStringLiteral("^project_bin_\\d+$"));
    if (secondaryBin.match(name).hasMatch()) {
        return QStringLiteral("project_bin");
    }
    return name;
}

QString ContextShortcutManager::contextLabel(const QString &contextId) const
{
    for (const auto &context : m_contexts) {
        if (context.id == contextId) {
            return context.label;
        }
    }
    return contextId;
}

QString ContextShortcutManager::actionLabel(const QString &actionId) const
{
    if (m_window) {
        if (QAction *action = m_window->actionCollection()->action(actionId)) {
            const QString label = KLocalizedString::removeAcceleratorMarker(action->text());
            if (!label.isEmpty()) {
                return label;
            }
        }
    }
    return actionId;
}

int ContextShortcutManager::specificityFor(const QString &contextId) const
{
    for (const auto &context : m_contexts) {
        if (context.id == contextId) {
            return context.specificity;
        }
    }
    return 0;
}

QStringList ContextShortcutManager::activeContexts() const
{
    return m_active;
}

QString ContextShortcutManager::paneForFocus() const
{
    if (!m_window) {
        return {};
    }
    if (QGuiApplication::applicationState() != Qt::ApplicationActive) {
        return {};
    }
    if (QApplication::activeModalWidget()) {
        return {};
    }
    const QWidget *active = QApplication::activeWindow();
    const bool otherWindow = active && active != m_window->window();
    if (auto *monitorManager = pCore->monitorManager()) {
        if (otherWindow || !active) {
            if (Monitor *clip = monitorManager->clipMonitor(); clip && clip->monitorIsFullScreen()) {
                return QStringLiteral("clipmonitor");
            }
            if (Monitor *project = monitorManager->projectMonitor(); project && project->monitorIsFullScreen()) {
                return QStringLiteral("projectmonitor");
            }
        }
    }
    if (QWidget *focus = QApplication::focusWidget()) {
        for (QWidget *widget = focus; widget; widget = widget->parentWidget()) {
            if (auto *dock = qobject_cast<KDDockWidgets::QtWidgets::DockWidget *>(widget)) {
                return normalizePaneName(dock->uniqueName());
            }
        }
    }
    if (otherWindow) {
        return {};
    }
    if (auto *dock = KDDockWidgets::DockRegistry::self()->focusedDockWidget()) {
        return normalizePaneName(dock->uniqueName());
    }
    return {};
}

ContextShortcutManager::Snapshot ContextShortcutManager::snapshot() const
{
    Snapshot state;
    state.pane = paneForFocus();
    state.contextActive = m_window && QGuiApplication::applicationState() == Qt::ApplicationActive && !QApplication::activeModalWidget();
    if (state.contextActive && state.pane.isEmpty()) {
        const QWidget *active = QApplication::activeWindow();
        if (active && active != m_window->window()) {
            // A non-fullscreen dialog or secondary surface is active: only global bindings apply.
            state.contextActive = false;
        }
    }
    state.editMode = 0;
    state.activeTool = int(pCore->activeTool());

    if (TimelineWidget *timeline = m_window ? m_window->getCurrentTimeline() : nullptr) {
        if (TimelineController *controller = timeline->controller()) {
            const auto selection = controller->selectionState();
            int total = selection.compositionCount + selection.subtitleCount;
            for (int count : selection.clipCounts) {
                total += count;
            }
            state.timelineHasSelection = total > 0;
            state.timelineZoneDefined = controller->zoneIn() >= 0 && controller->zoneOut() > controller->zoneIn();
        }
        if (auto model = timeline->model()) {
            state.editMode = int(model->editMode());
        }
    }

    if (auto *monitorManager = pCore->monitorManager()) {
        if (Monitor *clip = monitorManager->clipMonitor()) {
            state.clipPlaying = clip->isPlaying();
            const QPoint clipZone = clip->getZoneInfo();
            state.clipZoneDefined = clipZone.x() >= 0 && clipZone.y() > clipZone.x();
            state.clipHasClip = clip->currentController() != nullptr;
            state.clipFullscreen = clip->monitorIsFullScreen();
        }
        if (Monitor *project = monitorManager->projectMonitor()) {
            state.projectPlaying = project->isPlaying();
            const QPoint projectZone = project->getZoneInfo();
            state.projectZoneDefined = projectZone.x() >= 0 && projectZone.y() > projectZone.x();
            state.projectFullscreen = project->monitorIsFullScreen();
        }
    }

    if (auto audioDevice = pCore->getAudioDevice()) {
        const auto status = audioDevice->recordStatus();
        state.captureActive = status == MediaCapture::RecordMonitoring || status == MediaCapture::RecordRecording ||
                              status == MediaCapture::RecordShowingCountDown || status == MediaCapture::RecordBusy;
    }
    state.captureActive = state.captureActive || pCore->isMediaCapturing() || pCore->isMediaMonitoring() || pCore->captureShowsCountDown();

    if (KdenliveDoc *doc = pCore->currentDoc()) {
        state.projectModified = doc->isModified();
        state.projectBusy = doc->isBusy();
    }
    return state;
}

bool ContextShortcutManager::matches(const ContextInfo &context, const Snapshot &state) const
{
    if (!state.contextActive) {
        return false;
    }
    if (!context.pane.isEmpty() && context.pane != QLatin1String("*") && state.pane != context.pane) {
        return false;
    }
    if (context.specificity == kPaneSpecificity) {
        return !context.pane.isEmpty() && context.pane != QLatin1String("*") && state.pane == context.pane;
    }
    const QString &id = context.id;
    if (id == QLatin1String("timeline.selection")) return state.timelineHasSelection;
    if (id == QLatin1String("timeline.zone")) return state.timelineZoneDefined;
    if (id == QLatin1String("timeline.edit.normal")) return state.editMode == int(TimelineMode::NormalEdit);
    if (id == QLatin1String("timeline.edit.overwrite")) return state.editMode == int(TimelineMode::OverwriteEdit);
    if (id == QLatin1String("timeline.edit.insert")) return state.editMode == int(TimelineMode::InsertEdit);
    if (id == QLatin1String("timeline.tool.select")) return state.activeTool == int(ToolType::SelectTool);
    if (id == QLatin1String("timeline.tool.razor")) return state.activeTool == int(ToolType::RazorTool);
    if (id == QLatin1String("timeline.tool.spacer")) return state.activeTool == int(ToolType::SpacerTool);
    if (id == QLatin1String("timeline.tool.ripple")) return state.activeTool == int(ToolType::RippleTool);
    if (id == QLatin1String("timeline.tool.roll")) return state.activeTool == int(ToolType::RollTool);
    if (id == QLatin1String("timeline.tool.slip")) return state.activeTool == int(ToolType::SlipTool);
    if (id == QLatin1String("timeline.tool.slide")) return state.activeTool == int(ToolType::SlideTool);
    if (id == QLatin1String("timeline.tool.multicam")) return state.activeTool == int(ToolType::MulticamTool);
    if (id == QLatin1String("clipmonitor.playing")) return state.clipPlaying;
    if (id == QLatin1String("projectmonitor.playing")) return state.projectPlaying;
    if (id == QLatin1String("clipmonitor.zone")) return state.clipZoneDefined;
    if (id == QLatin1String("projectmonitor.zone")) return state.projectZoneDefined;
    if (id == QLatin1String("clipmonitor.hasclip")) return state.clipHasClip;
    if (id == QLatin1String("clipmonitor.fullscreen")) return state.clipFullscreen;
    if (id == QLatin1String("projectmonitor.fullscreen")) return state.projectFullscreen;
    if (id == QLatin1String("capture.active")) return state.captureActive;
    if (id == QLatin1String("project.modified")) return state.projectModified;
    if (id == QLatin1String("project.busy")) return state.projectBusy;
    return false;
}

void ContextShortcutManager::refreshContext()
{
    if (!m_initialized) {
        return;
    }
    const Snapshot state = snapshot();
    QStringList active;
    for (const auto &context : m_contexts) {
        if (matches(context, state)) {
            active.append(context.id);
        }
    }
    bool changed = active != m_active || state.pane != m_currentPane;
    m_currentPane = state.pane;
    m_active = active;
    if (changed) {
        Q_EMIT contextChanged();
    }
    if (!m_suspended) {
        applyEffectiveShortcuts(m_active);
    }
}

void ContextShortcutManager::applyEffectiveShortcuts(const QStringList &active)
{
    if (!m_window || m_applying || m_suspended) {
        return;
    }
    ensureLogicalSnapshot();

    QStringList ordered = active;
    std::stable_sort(ordered.begin(), ordered.end(),
                     [this](const QString &left, const QString &right) { return specificityFor(left) < specificityFor(right); });

    const KActionCollection *collection = m_window->actionCollection();
    QHash<QString, QList<QKeySequence>> finalOverrides;
    QHash<QString, int> winnerOrder;
    QList<QString> overrideActions;
    int contextOrder = 0;
    for (const QString &contextId : ordered) {
        const QHash<QString, Binding> contextBindings = effectiveBindings(contextId);
        if (contextBindings.isEmpty()) {
            ++contextOrder;
            continue;
        }
        for (auto it = contextBindings.constBegin(); it != contextBindings.constEnd(); ++it) {
            const QString &actionId = it.key();
            if (!collection->action(actionId)) {
                continue;
            }
            QList<QKeySequence> sequences;
            if (!it.value().disabled) {
                for (const QKeySequence &sequence : it.value().sequences) {
                    if (!sequence.isEmpty()) {
                        sequences.append(sequence);
                    }
                }
            }
            if (!finalOverrides.contains(actionId)) {
                overrideActions.append(actionId);
            }
            finalOverrides.insert(actionId, sequences);
            winnerOrder.insert(actionId, contextOrder);
        }
        ++contextOrder;
    }

    // Resolve the most specific active overrides first so they shadow less specific context
    // bindings as well as global shortcuts. Disabled overrides reserve no key and therefore do not
    // keep a less specific override's shadow alive.
    std::stable_sort(overrideActions.begin(), overrideActions.end(),
                     [&winnerOrder](const QString &left, const QString &right) { return winnerOrder.value(left) > winnerOrder.value(right); });

    QHash<QString, QList<QKeySequence>> desired = m_logical;
    QList<QKeySequence> reserved;
    for (const QString &actionId : overrideActions) {
        const QList<QKeySequence> sequences = finalOverrides.value(actionId);
        QList<QKeySequence> effective;
        for (const QKeySequence &sequence : sequences) {
            if (!reserved.contains(sequence)) {
                effective.append(sequence);
                reserved.append(sequence);
            }
        }
        desired.insert(actionId, effective);
    }
    for (auto it = desired.begin(); it != desired.end(); ++it) {
        if (finalOverrides.contains(it.key())) {
            continue;
        }
        for (const QKeySequence &sequence : reserved) {
            it.value().removeAll(sequence);
        }
    }

    m_applying = true;
    const auto actions = m_window->actionCollection()->actions();
    for (QAction *action : actions) {
        if (!action || action->objectName().isEmpty()) {
            continue;
        }
        const auto it = desired.constFind(action->objectName());
        if (it == desired.constEnd()) {
            continue;
        }
        if (action->shortcuts() != it.value()) {
            action->setShortcuts(it.value());
        }
    }
    m_applying = false;
}

void ContextShortcutManager::connectCurrentTimeline()
{
    if (!m_window || !m_window->m_timelineTabs) {
        return;
    }
    disconnect(m_zoneConnection);
    disconnect(m_selectionConnection);
    disconnect(m_editModeConnection);
    TimelineWidget *timeline = m_window->getCurrentTimeline();
    if (timeline) {
        if (TimelineController *controller = timeline->controller()) {
            m_zoneConnection = connect(controller, &TimelineController::zoneChanged, this, &ContextShortcutManager::scheduleRefresh);
            m_selectionConnection = connect(controller, &TimelineController::selectionStateChanged, this, &ContextShortcutManager::scheduleRefresh);
        }
        if (auto model = timeline->model()) {
            m_editModeConnection = connect(model.get(), &TimelineModel::editModeChanged, this, &ContextShortcutManager::scheduleRefresh);
        }
    }
}

void ContextShortcutManager::connectSignals()
{
    connect(qApp, &QApplication::focusChanged, this, &ContextShortcutManager::scheduleRefresh);
    connect(qGuiApp, &QGuiApplication::focusObjectChanged, this, &ContextShortcutManager::scheduleRefresh);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &ContextShortcutManager::scheduleRefresh);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &ContextShortcutManager::scheduleRefresh);
    connect(pCore.get(), &Core::activeToolChanged, this, &ContextShortcutManager::scheduleRefresh);
    connect(pCore.get(), &Core::loadingMessageHide, this, &ContextShortcutManager::scheduleRefresh);

    if (m_window && m_window->m_timelineTabs) {
        connect(m_window->m_timelineTabs, &QTabWidget::currentChanged, this, [this]() {
            connectCurrentTimeline();
            scheduleRefresh();
        });
        connect(m_window->m_timelineTabs, &TimelineTabs::selectionStateChanged, this, &ContextShortcutManager::scheduleRefresh);
        connect(m_window->m_timelineTabs, &TimelineTabs::timelineCreated, this, [this](TimelineWidget *timeline) {
            if (timeline && timeline->model()) {
                connect(timeline->model().get(), &TimelineModel::editModeChanged, this, &ContextShortcutManager::scheduleRefresh);
            }
        });
    }

    if (auto *monitorManager = pCore->monitorManager()) {
        connect(monitorManager, &MonitorManager::activeMonitorChanged, this, &ContextShortcutManager::scheduleRefresh);
        if (Monitor *clip = monitorManager->clipMonitor()) {
            connect(clip, &Monitor::playbackChanged, this, &ContextShortcutManager::scheduleRefresh);
            connect(clip, &Monitor::zoneUpdated, this, &ContextShortcutManager::scheduleRefresh);
            connect(clip, &Monitor::fullscreenChanged, this, &ContextShortcutManager::scheduleRefresh);
            if (MonitorProxy *proxy = clip->getControllerProxy()) {
                connect(proxy, &MonitorProxy::clipIdChanged, this, &ContextShortcutManager::scheduleRefresh);
                connect(proxy, &MonitorProxy::zoneChanged, this, &ContextShortcutManager::scheduleRefresh);
                connect(proxy, &MonitorProxy::activeMonitorChanged, this, &ContextShortcutManager::scheduleRefresh);
            }
        }
        if (Monitor *project = monitorManager->projectMonitor()) {
            connect(project, &Monitor::playbackChanged, this, &ContextShortcutManager::scheduleRefresh);
            connect(project, &Monitor::zoneUpdated, this, &ContextShortcutManager::scheduleRefresh);
            connect(project, &Monitor::fullscreenChanged, this, &ContextShortcutManager::scheduleRefresh);
            if (MonitorProxy *proxy = project->getControllerProxy()) {
                connect(proxy, &MonitorProxy::zoneChanged, this, &ContextShortcutManager::scheduleRefresh);
                connect(proxy, &MonitorProxy::activeMonitorChanged, this, &ContextShortcutManager::scheduleRefresh);
            }
        }
    }

    if (auto audioDevice = pCore->getAudioDevice()) {
        connect(audioDevice.get(), &MediaCapture::recordStatusChanged, this, &ContextShortcutManager::scheduleRefresh);
    }
    if (KdenliveDoc *doc = pCore->currentDoc()) {
        connect(doc, &KdenliveDoc::docModified, this, &ContextShortcutManager::scheduleRefresh);
    }
}

QString ContextShortcutManager::serializeBinding(const Binding &binding) const
{
    if (binding.disabled || binding.sequences.isEmpty()) {
        return QStringLiteral("none");
    }
    QList<QKeySequence> sequences;
    for (const QKeySequence &sequence : binding.sequences) {
        if (!sequence.isEmpty()) {
            sequences.append(sequence);
        }
    }
    if (sequences.isEmpty()) {
        return QStringLiteral("none");
    }
    return QKeySequence::listToString(sequences);
}

ContextShortcutManager::Binding ContextShortcutManager::parseBinding(const QString &value) const
{
    Binding binding;
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || trimmed == QLatin1String("none")) {
        binding.disabled = true;
        return binding;
    }
    // Qt serializes shortcut lists with ';', but accept comma-separated legacy
    // values as well (without breaking a literal comma key such as Ctrl+,).
    static const QRegularExpression legacyCommaSeparator(QStringLiteral("\\s*,\\s+"));
    QString normalized = trimmed;
    if (!normalized.contains(QLatin1Char(';')) && legacyCommaSeparator.match(normalized).hasMatch()) {
        normalized.replace(legacyCommaSeparator, QStringLiteral("; "));
    }
    const QList<QKeySequence> sequences = QKeySequence::listFromString(normalized);
    for (const QKeySequence &sequence : sequences) {
        if (!sequence.isEmpty()) {
            binding.sequences.append(sequence);
        }
    }
    if (binding.sequences.isEmpty()) {
        binding.disabled = true;
    }
    return binding;
}

void ContextShortcutManager::loadConfig()
{
    m_bindings.clear();
    m_globalOverrides.clear();
    QString path = contextShortcutPath();
    if (!QFile::exists(path) && QFile::exists(legacyContextShortcutPath())) {
        path = legacyContextShortcutPath();
    }
    QFile file(path);
    if (file.exists() && file.open(QIODevice::ReadOnly)) {
        const QByteArray data = file.readAll();
        if (!data.trimmed().isEmpty()) {
            const toml::parse_result result = toml::parse(std::string_view(data.constData(), size_t(data.size())), path.toStdString());
            if (!result) {
                const std::string_view description = result.error().description();
                qWarning() << "Failed to parse shortcut config" << path << QString::fromUtf8(description.data(), int(description.size()));
            } else {
                const auto parseNode = [this](const toml::node &node) -> Binding {
                    if (const auto *stringValue = node.as_string()) {
                        return parseBinding(QString::fromStdString(stringValue->get()));
                    }
                    if (const auto *arrayValue = node.as_array()) {
                        Binding binding;
                        for (const auto &element : *arrayValue) {
                            const auto *item = element.as_string();
                            if (!item) {
                                continue;
                            }
                            const Binding parsed = parseBinding(QString::fromStdString(item->get()));
                            if (!parsed.disabled) {
                                binding.sequences.append(parsed.sequences);
                            }
                        }
                        if (binding.sequences.isEmpty()) {
                            binding.disabled = true;
                        }
                        return binding;
                    }
                    return {};
                };
                if (const toml::table *global = result.table()["global"].as_table()) {
                    for (const auto &[key, node] : *global) {
                        const QString keyString = QString::fromUtf8(key.str().data(), int(key.str().size()));
                        const Binding binding = parseNode(node);
                        if (binding.isSet()) {
                            m_globalOverrides.insert(keyString, binding);
                        }
                    }
                }
                if (const toml::table *contexts = result.table()["contexts"].as_table()) {
                    std::function<void(const toml::table &, const QStringList &)> parseTable;
                    parseTable = [&](const toml::table &table, const QStringList &prefix) {
                        for (const auto &[key, node] : table) {
                            const QString keyString = QString::fromUtf8(key.str().data(), int(key.str().size()));
                            if (const auto *subTable = node.as_table()) {
                                parseTable(*subTable, prefix + QStringList{keyString});
                            } else {
                                const Binding binding = parseNode(node);
                                if (binding.isSet()) {
                                    m_bindings[prefix.join(QLatin1Char('.'))].insert(keyString, binding);
                                }
                            }
                        }
                    };
                    parseTable(*contexts, {});
                }
            }
        }
    }
    if (m_initialized) {
        refreshContext();
    }
}

void ContextShortcutManager::saveConfig()
{
    toml::table global;
    if (m_window) {
        ensureLogicalSnapshot();
        const auto actions = m_window->actionCollection()->actions();
        for (QAction *action : actions) {
            if (!action || action->objectName().isEmpty()) {
                continue;
            }
            const QVariant configurable = action->property("isShortcutConfigurable");
            if (configurable.isValid() && !configurable.toBool()) {
                continue;
            }
            const auto logical = m_logical.constFind(action->objectName());
            if (logical == m_logical.constEnd()) {
                continue;
            }
            const QList<QKeySequence> defaults = KActionCollection::defaultShortcuts(action);
            if (logical.value() == defaults) {
                continue;
            }
            Binding binding;
            binding.sequences = logical.value();
            binding.disabled = logical.value().isEmpty();
            global.insert_or_assign(action->objectName().toStdString(), serializeBinding(binding).toStdString());
        }
    }
    toml::table contexts;
    std::function<toml::table *(toml::table &, const QStringList &, int)> ensureTable;
    ensureTable = [&](toml::table &parent, const QStringList &parts, int index) -> toml::table * {
        const std::string key = parts.at(index).toStdString();
        toml::table *child = parent[key].as_table();
        if (!child) {
            auto result = parent.insert_or_assign(key, toml::table{});
            child = result.first->second.as_table();
        }
        if (!child) {
            return nullptr;
        }
        if (index == parts.size() - 1) {
            return child;
        }
        return ensureTable(*child, parts, index + 1);
    };

    for (auto ctxIt = m_bindings.constBegin(); ctxIt != m_bindings.constEnd(); ++ctxIt) {
        if (ctxIt.value().isEmpty()) {
            continue;
        }
        toml::table *contextTable = ensureTable(contexts, ctxIt.key().split(QLatin1Char('.')), 0);
        if (!contextTable) {
            continue;
        }
        for (auto it = ctxIt.value().constBegin(); it != ctxIt.value().constEnd(); ++it) {
            if (!it.value().isSet()) {
                continue;
            }
            contextTable->insert_or_assign(it.key().toStdString(), serializeBinding(it.value()).toStdString());
        }
    }

    const QString path = contextShortcutPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "Failed to open context shortcut config for writing" << path << file.errorString();
        return;
    }
    std::ostringstream output;
    output << "# Kdenlive shortcut schema.\n"
           << "# [global] stores global shortcuts that differ from compiled defaults.\n"
           << "# [contexts.*] stores sparse pane/state overrides.\n"
           << "# Action values are shortcut strings, an array of shortcut strings, or \"none\".\n\n";
    toml::table root;
    root.insert_or_assign(QStringLiteral("global").toStdString(), std::move(global));
    root.insert_or_assign(QStringLiteral("contexts").toStdString(), std::move(contexts));
    output << toml::toml_formatter{root} << '\n';
    file.write(QByteArray::fromStdString(output.str()));
    if (!file.commit()) {
        qWarning() << "Failed to save context shortcut config" << path << file.errorString();
    }
}

bool ContextShortcutManager::hasBinding(const QString &contextId, const QString &actionId) const
{
    return binding(contextId, actionId).isSet();
}

ContextShortcutManager::Binding ContextShortcutManager::binding(const QString &contextId, const QString &actionId) const
{
    const auto ctx = m_bindings.constFind(contextId);
    if (ctx != m_bindings.constEnd()) {
        const auto it = ctx->constFind(actionId);
        if (it != ctx->constEnd()) {
            return it.value();
        }
    }
    return defaultBinding(contextId, actionId);
}

ContextShortcutManager::Binding ContextShortcutManager::defaultBinding(const QString &contextId, const QString &actionId) const
{
    const auto ctx = m_defaultBindings.constFind(contextId);
    if (ctx == m_defaultBindings.constEnd()) {
        return {};
    }
    const auto it = ctx->constFind(actionId);
    return it == ctx->constEnd() ? Binding{} : it.value();
}

bool ContextShortcutManager::hasOverride(const QString &contextId, const QString &actionId) const
{
    const auto ctx = m_bindings.constFind(contextId);
    return ctx != m_bindings.constEnd() && ctx->contains(actionId);
}

QString ContextShortcutManager::conflictForBinding(const QString &contextId, const QString &actionId, const QList<QKeySequence> &sequences) const
{
    const QHash<QString, Binding> contextBindings = effectiveBindings(contextId);
    for (auto it = contextBindings.constBegin(); it != contextBindings.constEnd(); ++it) {
        if (it.key() == actionId || it.value().disabled) {
            continue;
        }
        for (const QKeySequence &sequence : sequences) {
            if (!sequence.isEmpty() && it.value().sequences.contains(sequence)) {
                return it.key();
            }
        }
    }
    return {};
}

bool ContextShortcutManager::setBinding(const QString &contextId, const QString &actionId, const Binding &binding)
{
    if (contextId.isEmpty() || actionId.isEmpty()) {
        return false;
    }
    Binding normalized = binding;
    if (!normalized.disabled) {
        QList<QKeySequence> clean;
        for (const QKeySequence &sequence : normalized.sequences) {
            if (!sequence.isEmpty()) {
                clean.append(sequence);
            }
        }
        normalized.sequences = clean;
        if (normalized.sequences.isEmpty()) {
            removeBinding(contextId, actionId);
            return true;
        }
    } else {
        normalized.sequences.clear();
    }
    m_bindings[contextId].insert(actionId, normalized);
    Q_EMIT bindingsChanged();
    if (!m_suspended) {
        applyEffectiveShortcuts(m_active);
    }
    return true;
}

void ContextShortcutManager::removeBinding(const QString &contextId, const QString &actionId)
{
    const auto ctx = m_bindings.find(contextId);
    if (ctx == m_bindings.end()) {
        return;
    }
    if (ctx->remove(actionId) > 0) {
        if (ctx->isEmpty()) {
            m_bindings.erase(ctx);
        }
        Q_EMIT bindingsChanged();
        if (!m_suspended) {
            applyEffectiveShortcuts(m_active);
        }
    }
}

void ContextShortcutManager::clearContext(const QString &contextId)
{
    if (m_bindings.remove(contextId) > 0) {
        Q_EMIT bindingsChanged();
        if (!m_suspended) {
            applyEffectiveShortcuts(m_active);
        }
    }
}

void ContextShortcutManager::clearAllBindings()
{
    if (m_bindings.isEmpty()) {
        return;
    }
    m_bindings.clear();
    Q_EMIT bindingsChanged();
    if (!m_suspended) {
        applyEffectiveShortcuts(m_active);
    }
}

QList<QKeySequence> ContextShortcutManager::logicalShortcuts(const QString &actionId) const
{
    if (m_window) {
        if (QAction *action = m_window->actionCollection()->action(actionId)) {
            const auto it = m_logical.constFind(actionId);
            if (it != m_logical.constEnd()) {
                return it.value();
            }
            return action->shortcuts();
        }
    }
    return {};
}

QKeySequence ContextShortcutManager::logicalShortcut(const QString &actionId) const
{
    const auto sequences = logicalShortcuts(actionId);
    return sequences.isEmpty() ? QKeySequence() : sequences.first();
}

QList<QAction *> ContextShortcutManager::configurableActions() const
{
    QList<QAction *> result;
    if (!m_window) {
        return result;
    }
    const auto actions = m_window->actionCollection()->actions();
    for (QAction *action : actions) {
        if (!action || action->objectName().isEmpty() || action->text().isEmpty()) {
            continue;
        }
        const QVariant configurable = action->property("isShortcutConfigurable");
        if (configurable.isValid() && !configurable.toBool()) {
            continue;
        }
        result.append(action);
    }
    std::stable_sort(result.begin(), result.end(), [](QAction *left, QAction *right) {
        const int compare =
            QString::localeAwareCompare(KLocalizedString::removeAcceleratorMarker(left->text()), KLocalizedString::removeAcceleratorMarker(right->text()));
        if (compare != 0) {
            return compare < 0;
        }
        return left->objectName() < right->objectName();
    });
    return result;
}
