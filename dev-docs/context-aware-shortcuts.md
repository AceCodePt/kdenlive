# Context-aware shortcuts

This document describes the context-aware shortcut implementation in the
`feature/context-aware-shortcuts` fork and the keyboard layout applied on top of
it. It is intended as a review guide for the code and the configuration.

## Overview

Global shortcuts are still owned by KXmlGui and persisted in the user's local
`kxmlgui5/kdenlive/kdenliveui.rc`. A dedicated TOML schema under
`~/.config/kdenlive/shortcuts.toml` stores both sparse global overrides and
pane/state-specific overrides. The manager applies those overrides on startup,
so the TOML file also acts as a recovery snapshot when the KXmlGui configuration
is reset or damaged. The legacy `~/.local/share/kdenlive/contextshortcuts.toml`
path is read as a fallback when the new file does not exist.

Resolution order, from lowest to highest precedence:

1. global shortcut from KXmlGui;
2. global-state context (`project.modified`, `project.busy`, `capture.active`);
3. pane context (for example `timeline` or `clipmonitor`);
4. pane-state context (for example `timeline.selection` or `clipmonitor.playing`).

A context override shadows the bound key on other actions while that context is
active. Disabled overrides (`"none"`) suppress an action in that context without
reserving its key. Unset context actions inherit the current global shortcut.

## Implementation

### Context tracking and resolution

- `src/shortcuts/contextshortcutmanager.{h,cpp}` tracks the active pane and
  application state, snapshots logical global shortcuts, and temporarily applies
  effective shortcuts to the real `QAction` objects.
- `paneForFocus()` detects focused KDDockWidgets panes, including floating dock
  windows. Fullscreen clip/project monitors map to `clipmonitor` / `projectmonitor`.
  Secondary non-dock windows fall back to global shortcuts.
- The manager suspends itself before any global shortcut editing, toolbar
  editing, preferences, or application close so temporary effective shortcuts
  can never be persisted as global shortcuts.
- `refreshContext()` uses a queued zero-interval timer to coalesce normal focus
  and state changes. `triggerKey()` forces a synchronous refresh for fullscreen
  QML monitor key handling.

### Persistence

Shortcut configuration is stored in:

```
~/.config/kdenlive/shortcuts.toml
```

Schema:

```toml
[global]
project_bin = 'E'
remove_focus = 'none'

[contexts.timeline]
cut_timeline_clip = 'S'

[contexts.timeline.selection]
extract_clip = 'Shift+D'

[contexts.project_bin]
search_bin = '/'
```

Values may be a shortcut string, an array of shortcut strings, or `"none"`.
`[global]` contains only shortcuts that differ from compiled defaults. On startup
those entries are applied on top of the KXmlGui state, then `[contexts.*]`
overlays are resolved. Saving after a `KShortcutsDialog` edit or context edit
refreshes the sparse global section and the context section together. This keeps
the file usable as a recovery source after a configuration reset while stock
keyboard schemes and KXmlGui persistence continue to work normally.

TOML is parsed with header-only `toml++`; there is no runtime library link.

### Editor and actions

- `ContextShortcutDialog` is opened from the separate
  **Configure Context Shortcuts…** action. It edits sparse overrides, supports
  inheritance, disabling, context reset, and single-key recording.
- The stock `KShortcutsDialog` remains the editor for global shortcuts and
  keyboard schemes.
- `remove_focus` is a normal `QAction` with default `Esc`. Context resolution can
  shadow it. It hides an active command bar, closes the focused floating dock,
  or returns focus to the timeline.
- `close_focused_floating_pane` closes only a focused dock hosted in a floating
  window. `close_floating_panes` closes every dock hosted in floating windows.
  Both are in the View menu (`kdenliveui.rc` version 255).
- Opening a pane through its toggle action now raises, activates, and focuses a
  floating dock. The opened floating window receives the main-window shortcut
  actions so shortcuts continue to work while it is active.
- Clip Monitor audio thumbnails are shown by default
  (`alwaysShowMonitorAudio = true`) so waveform/ruler zoom work without relying
  on hovering over the lower third of the monitor.
- Opening a floating Clip/Project Monitor reactivates and refreshes it once
  the floating window is visible, so the first frame renders immediately even
  when the clip was selected while the monitor was hidden.
- Floating panes use per-dock minimum and preferred sizes instead of
  KDDockWidgets' tiny minimum geometry (for example monitors require at least
  600x400 and open around 40% of the main window width by default). Move/resize
  events are tracked for each floating window, and the last usable geometry is
  saved per dock ID in the `[FloatingPaneGeometry]` group of `kdenliverc`. When
  a floating pane reopens, that geometry is restored if it still fits the pane
  minimum and intersects a screen; otherwise the per-dock default is used.
- `ContextShortcutDialog` uses `KKeySequenceWidget::setPatterns(Key |
  ModifierAndKey)` for single-key recording.
- `monitor_time_zoomin`, `monitor_time_zoomout`, and `monitor_time_zoomreset`
  zoom the active monitor's time ruler (and audio waveform) around the playhead.
  They share the same `MonitorProxy::zoomTimeIn` / `zoomTimeOut` logic used by
  `Ctrl`+wheel on the ruler. The older `monitor_zoomin` / `monitor_zoomout` /
  `monitor_zoomreset` actions remain pixel/image zoom controls and are not bound
  to keys in the monitor contexts.
- `go_to_timecode` is bound to `/` in the `timeline`, `clipmonitor`, and
  `projectmonitor` contexts; `/` remains bin search in `project_bin`. It opens a
  modal timestamp dialog for the focused timeline: Clip Monitor seeks the clip
  timeline, while Project Monitor and Timeline seek the active sequence. Input
  is whole seconds (`12`), minutes:seconds (`1:30`), or hours:minutes:seconds
  (`1:02:03`); a leading `+` or `-` moves relative to the current playhead.
  Values are converted with the project FPS (rounded) and clamped to the
  target's frame range. `Enter` commits, `Esc` cancels, malformed input is
  rejected without moving the playhead, and focus returns to the previously
  focused pane after the dialog closes. Because the dialog is modal, single-key
  shortcuts are not triggered while typing.

## Applied keyboard layout

The layout below is the configuration currently applied in the user's dotfiles.
Plain editing keys are pane-scoped; workspace controls are global. `Ctrl++` /
`Ctrl+-` / `Ctrl+0` always zoom the time axis of the focused surface (timeline or
monitor ruler), not the rendered video pixels.

### Global workspace controls

| Keys | Action |
| --- | --- |
| `E` | Toggle/focus Project Bin |
| `Alt+E` | Toggle Effect Stack |
| `Alt+M` | Toggle Markers pane |
| `Alt+J` / `Alt+K` | Previous/next sequence |
| `R` / `U` | Redo / undo |
| `Esc` | Close focused floating pane / remove focus |
| `;` | Remove focus |
| `:` | Command bar |
| `Ctrl+Shift+P` | Configure keyboard shortcuts |
| `Ctrl+X` | Standard cut |

### Timeline

| Keys | Action |
| --- | --- |
| `H` / `L` | Previous/next frame |
| `Shift+H` / `Shift+L` | Previous/next second |
| `Alt+H` / `Alt+L` | Previous/next edit/snap point |
| `{` / `}` | Previous/next timeline marker |
| `/` | Go to timestamp in sequence timeline |
| `S` | Split/cut clip at playhead |
| `Q` / `W` | Resize clip start/end |
| `D` | Delete timeline selection |
| `Y` / `P` | Copy/paste timeline selection |
| `Shift+D` | Extract/ripple-delete selection |
| `m` | Add/remove timeline marker |
| `X` | Razor tool |
| `M` | Spacer tool |
| `I` / `O` | Set timeline zone in/out |
| `Shift+I` / `Shift+O` | Jump to zone start/end |
| `Shift+X` | Extract timeline zone |
| `Z` | Lift timeline zone |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom in/out/fit timeline |

### Clip Monitor

| Keys | Action |
| --- | --- |
| `H` / `L` | Previous/next frame |
| `Shift+H` / `Shift+L` | Previous/next second |
| `Alt+H` / `Alt+L` | Clip start/end |
| `{` / `}` | Clip zone start/end |
| `/` | Go to timestamp in clip timeline |
| `I` / `O` | Set clip zone in/out |
| `m` | Add clip marker |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom monitor time ruler/waveform in/out/reset around playhead |

### Project Monitor

| Keys | Action |
| --- | --- |
| `H` / `L` | Previous/next frame |
| `Shift+H` / `Shift+L` | Previous/next second |
| `Alt+H` / `Alt+L` | Zone start/end |
| `{` / `}` | Previous/next timeline marker |
| `/` | Go to timestamp in sequence timeline |
| `I` / `O` | Set timeline zone in/out |
| `m` | Add timeline marker |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom monitor time ruler in/out/reset around playhead |

### Project Bin

| Keys | Action |
| --- | --- |
| `Q` | Close focused floating Project Bin |
| `/` | Search bin clip |
| `a` | Add clip/folder |
| `c` | Create folder |
| `D` | Delete selected bin clip |
| `r` | Reload selected clip |

### Markers pane (when enabled)

| Keys | Action |
| --- | --- |
| `{` / `}` | Previous/next marker |
| `m` | Add/remove timeline marker |
| `D` | Delete focused marker |

### Effect Stack (when enabled)

| Keys | Action |
| --- | --- |
| `k` | Add/remove keyframe at playhead |
| `H` / `L` | Previous/next keyframe |
| `D` | Delete focused effect |

## Review checklist

- Verify context edits never leak into global `QAction` persistence while
  `KShortcutsDialog`, toolbar editing, preferences, or close are active.
- Verify `~/.config/kdenlive/shortcuts.toml` restores both global and context
  shortcuts after the local KXmlGui configuration is reset or removed.
- Verify global defaults cleared in the local `kdenliveui.rc` do not reappear
  when switching panes.
- Verify the same key resolves differently by focus, e.g. `Q` trims in Timeline
  and closes a floating Project Bin, and `Alt+H/L` jumps edit points, clip
  bounds, or zone bounds depending on the focused monitor.
- Verify `Ctrl++` / `Ctrl+-` / `Ctrl+0` in the Clip and Project Monitors zoom
  and reset the time ruler/waveform around the playhead rather than changing
  the rendered image zoom.
- Verify `/` seeks the focused timeline with `12`, `1:30`, `1:02:03`, and
  relative `+`/`-` forms, keeps `/` as bin search in Project Bin, rejects
  malformed input, and does not leak single-key shortcuts while typing.
- Verify floating and fullscreen panes use their pane context and still receive
  global shortcuts.
- Check TOML parsing/writing for arrays, nested contexts, and `"none"`.
- Test with `CMAKE_PREFIX_PATH=/tmp/opencode/kdenlive-build/ecmroot/usr` and
  build tree `/tmp/opencode/kdenlive-fork-build`.
