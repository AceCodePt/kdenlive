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
3. compiled built-in context defaults and TOML context overrides for a pane
   context (for example `timeline` or `clipmonitor`);
4. pane-state context (for example `timeline.selection` or
   `clipmonitor.playing`).

The fork also ships a small set of built-in context defaults. They are applied
in `ContextShortcutManager` before the TOML file is loaded, so resetting or
deleting `~/.config/kdenlive/shortcuts.toml` restores them. TOML context entries
override those defaults; `ContextShortcutDialog` labels built-in values as
defaults and offers **Reset to Default**.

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
those entries are applied on top of the KXmlGui state, then built-in context
defaults and `[contexts.*]` overlays are resolved. Saving after a
`KShortcutsDialog` edit or context edit refreshes the sparse global section and
the user context overrides together. This keeps the file usable as a recovery
source after a configuration reset while stock keyboard schemes and KXmlGui
persistence continue to work normally.

TOML is parsed with header-only `toml++`; there is no runtime library link.

### Built-in context defaults

- **Clip Monitor**: `V` sets the source clip in point and `Y` sets its out
  point; `P` / `Shift+P` insert/overwrite that zone into the active sequence at
  the timeline playhead. Timeline-zone extraction/lift actions are disabled by
  default in this context.
- **Project Bin**: `P` / `Shift+P` insert/overwrite the active Clip Monitor zone
  into the focused sequence without leaving the bin.
- **Timeline and Project Monitor**: `P` inserts the Clip Monitor zone at the
  timeline playhead and `Shift+P` overwrites with it. When no target track is
  armed, the focused/active track is used as a fallback (with its mirrored
  audio/video track for A/V clips); existing target tracks keep priority.
  Timeline-zone in/out, zone-seeking, extract, and lift actions are disabled by
  default so keyboard timeline zoning is not part of the default map.
- **Timeline**: `Y` copies the timeline selection; pasting copied timeline
  clips inherits the global `Ctrl+V` shortcut. `k` / `j` move the active track
  focus up/down through the visible timeline tracks. `Shift+K` / `Shift+J` move
  the clip under the playhead on the focused track up/down one track; with
  multiple clips selected the whole selection moves together, and linked A/V
  or grouped clips follow their group. `E` jumps to the end of
  the clip under the playhead on the focused track (or the next clip's end when
  already at a clip end), `W` jumps to the next clip start or the sequence end
  when no next clip remains, and `B` jumps to the current clip start when inside
  it, otherwise the previous clip start.
- **Marker slots** (assigned through the applied global shortcut map, not
  compiled defaults): ten per-sequence playhead slots are bound to
  `Alt+1` … `Alt+9`/`Alt+0` for jumping and `Alt+Shift+1` … `Alt+Shift+9`/`Alt+Shift+0`
  for setting a regular timeline marker at the current playhead. Slots 1–5
  also accept `Alt+Y`/`U`/`I`/`O`/`P` and `Alt+Shift+Y`/`U`/`I`/`O`/`P`.
  The markers are labeled `Marker 1` … `Marker 10` (a note can be kept after
  the label); moving, recoloring, or deleting them in the Markers pane updates
  the shortcut target, and keeping the `Marker N` prefix lets the shortcut find
  it.
- The old stock `V` / `B` zone-insert defaults and global `I` / `O` mark-in/out
  defaults are removed from the corresponding action registration. TOML or
  `ContextShortcutDialog` edits layer over these defaults.
- New projects default to `Use Timeline Zone for Insert` off, so insertion uses
  the timeline playhead and the Clip Monitor zone. Timeline target tracks are
  opt-in: opening a project or selecting a bin clip does not auto-select a
  default video/audio target. Click a track's target area to choose one;
  `P` / `Shift+P` fall back to the focused track when no explicit target is set.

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
  modal jump dialog for the focused timeline: Clip Monitor seeks the clip
  timeline, while Project Monitor and Timeline seek the active sequence. Input
  is whole seconds (`12`), minutes:seconds (`1:30`), or hours:minutes:seconds
  (`1:02:03`); a leading `+` or `-` moves relative to the current playhead.
  Values are converted with the project FPS (rounded) and clamped to the
  target's frame range. In the Timeline context only, input that is not a valid
  timestamp is treated as a case-insensitive substring search over timeline
  marker names: `Enter` jumps to the next matching marker at/after the playhead
  (wrapping around), and the timeline actions `marker_search_next` / `n` and
  `marker_search_previous` / `Shift+N` repeat that search through the matching
  markers. `Esc` cancels, malformed input or no matching marker is rejected
  without moving the playhead, and focus returns to the previously focused pane
  after the dialog closes. Because the dialog is modal, single-key shortcuts are
  not triggered while typing.

## Applied keyboard layout

The layout below is the configuration currently applied in the user's dotfiles.
Plain editing keys are pane-scoped; workspace controls are global. `Ctrl++` /
`Ctrl+-` / `Ctrl+0` always zoom the time axis of the focused surface (timeline or
monitor ruler), not the rendered video pixels.

### Global workspace controls

| Keys | Action |
| --- | --- |
| `Alt+E` | Toggle/focus Project Bin |
| `Alt+M` | Toggle Markers pane |
| `Alt+J` / `Alt+K` | Previous/next sequence |
| `Alt+1` … `Alt+9`, `Alt+0` | Jump to marker slot 1–10 |
| `Alt+Shift+1` … `Alt+Shift+9`, `Alt+Shift+0` | Set marker slot 1–10 at timeline playhead |
| `Alt+Y` / `U` / `I` / `O` / `P` | Jump to marker slot 1–5 (aliases) |
| `Alt+Shift+Y` / `U` / `I` / `O` / `P` | Set marker slot 1–5 at timeline playhead (aliases) |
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
| `Alt+Shift+H` / `Alt+Shift+L` | Previous/next edit/snap point |
| `{` / `}` | Previous/next timeline marker |
| `k` / `j` | Focus track above/below |
| `Shift+K` / `Shift+J` | Move clip (or selection/group) under playhead on focused track up/down one track |
| `E` | End of clip under playhead on focused track |
| `W` / `B` | Next clip start / previous (or current) clip start |
| `V` | Select clip under playhead on focused track, or deselect it if already selected |
| `Shift+V` | Toggle that clip in the current selection |
| `Left` / `Right` | Nudge selected clip(s) 1 frame left/right |
| `Shift+Left` / `Shift+Right` | Nudge selected clip(s) 1 second left/right |
| `/` | Go to timestamp or search a timeline marker name |
| `n` / `Shift+N` | Next / previous marker matching the last marker search |
| `S` | Split/cut clip at playhead |
| `D` | Delete timeline selection, or with no selection delete the clip under the playhead on the focused track |
| `Y` | Copy timeline selection |
| `Ctrl+V` | Paste copied timeline selection |
| `P` | Insert Clip Monitor zone at timeline playhead |
| `Shift+P` | Overwrite with Clip Monitor zone at timeline playhead |
| `Shift+D` | Extract/ripple-delete selection, or with no selection extract the clip under the playhead on the focused track |
| `m` | Add/remove timeline marker |
| `X` | Razor tool |
| `M` | Spacer tool |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom in/out/fit timeline |

### Clip Monitor

| Keys | Action |
| --- | --- |
| `H` / `L` | Previous/next frame |
| `Shift+H` / `Shift+L` | Previous/next second |
| `Alt+Shift+H` / `Alt+Shift+L` | Clip start/end |
| `{` / `}` | Clip zone start/end |
| `/` | Go to timestamp in clip timeline |
| `V` | Set clip zone in point |
| `Y` | Set clip zone out point |
| `P` | Insert clip zone at sequence playhead |
| `Shift+P` | Overwrite with clip zone at sequence playhead |
| `m` | Add clip marker |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom monitor time ruler/waveform in/out/reset around playhead |

### Project Monitor

| Keys | Action |
| --- | --- |
| `H` / `L` | Previous/next frame |
| `Shift+H` / `Shift+L` | Previous/next second |
| `{` / `}` | Previous/next timeline marker |
| `/` | Go to timestamp in sequence timeline |
| `P` | Insert Clip Monitor zone at timeline playhead |
| `Shift+P` | Overwrite with Clip Monitor zone at timeline playhead |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom monitor time ruler in/out/reset around playhead |

### Project Bin

| Keys | Action |
| --- | --- |
| `Q` | Close focused floating Project Bin |
| `/` | Search bin clip |
| `P` | Insert clip zone at focused sequence playhead |
| `Shift+P` | Overwrite with clip zone at focused sequence playhead |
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
  and closes a floating Project Bin, and `Alt+Shift+H/L` jumps edit points, clip
  bounds, or zone bounds depending on the focused monitor.
- Verify `Ctrl++` / `Ctrl+-` / `Ctrl+0` in the Clip and Project Monitors zoom
  and reset the time ruler/waveform around the playhead rather than changing
  the rendered image zoom.
- Verify `/` seeks the focused timeline with `12`, `1:30`, `1:02:03`, and
  relative `+`/`-` forms, searches timeline markers by case-insensitive
  substring in Timeline context, cycles matches with `n`/`Shift+N`, keeps `/`
  as bin search in Project Bin, rejects malformed/no-match input, and does not
  leak single-key shortcuts while typing.
- Verify Clip Monitor `V`/`Y` set the source zone, `P`/`Shift+P` in Timeline or
  Project Monitor insert/overwrite that zone at the playhead, timeline `Y`
  copies and `Ctrl+V` pastes clips, and Timeline/Project Monitor `I`/`O` do not
  create a timeline zone.
- Verify resetting `shortcuts.toml` restored the built-in `V`/`Y`/`P` defaults
  and `ContextShortcutDialog` labels them as defaults.
- Verify floating and fullscreen panes use their pane context and still receive
  global shortcuts.
- Check TOML parsing/writing for arrays, nested contexts, and `"none"`.
- Test with `CMAKE_PREFIX_PATH=/tmp/opencode/kdenlive-build/ecmroot/usr` and
  build tree `/tmp/opencode/kdenlive-fork-build`.
