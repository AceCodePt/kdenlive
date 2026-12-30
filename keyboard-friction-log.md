# Keyboard-first friction log

Single place to capture anything that slowed down or blocked **keyboard-only** editing during
the Kdenlive training, and every time the mouse had to be touched.

Purpose: raw observations for later review and for handing to an agent — **not** a fix list, and
not a place to prescribe new bindings. Record what happened, what you expected, and whether a
mouse was involved. Add new rows/entries at the bottom (or newest first — keep the IDs stable).

**Statuses:** `open` · `workaround` (user rebound/avoided it) · `fixed` · `observation` (not a problem)

---

## Log

### KF-002 — Add-clip file dialog opens tiny
- **Date:** 2026-12-30 · **Task:** E04 · **Area:** File chooser when adding a clip
- **What happened:** The dialog that appeared to load the clip was extremely small/minimized —
  the correct folder was shown, but effectively no files were visible. Had to press Down to
  find the intended file.
- **Impact:** couldn't see the file list; navigated blind with arrow keys.
- **Mouse used?** no
- **Status:** fixed

### KF-003 — Paste/insert at playhead was "weird and wonky"
- **Date:** 2026-12-30 · **Task:** E04 · **Area:** Insert/overwrite clip at playhead
- **What happened:** Pasting the clip onto the timeline did not work at first, then worked on retry.
  Cause unclear from the user's point of view (focus/target/zone state?).
- **Impact:** lost time and trust in the action; unclear what changed between failure and success.
- **Mouse used?** no
- **Status:** open

### KF-004 — Clip-head jump after paste felt natural (observation)
- **Date:** 2026-12-30 · **Task:** E04 · **Area:** Timeline navigation
- **What happened:** After pasting with `P`, pressing `B` went back to the head of the clip —
  vim-like, worked as desired.
- **Mouse used?** no
- **Status:** observation

### KF-005 — Choosing a specific target track (watch item, unconfirmed)
- **Date:** 2026-12-30 · **Task:** E04 · **Area:** Timeline track targeting
- **What happened:** Not hit yet (clip landed on the fallback track), but target-track selection is
  documented as a click/opt-in gesture. Flag if it ever forces the mouse.
- **Mouse used?** n/a
- **Status:** watch

### KF-006 — Custom marker names (watch item, unconfirmed)
- **Date:** 2026-12-30 · **Task:** E06 · **Area:** Markers
- **What happened:** Not hit yet — renaming a marker with a custom comment is suspected to need
  double-clicking the marker. Flag if the keyboard path is missing.
- **Mouse used?** n/a
- **Status:** watch

### KF-007 — Navigation between clips, not between sound events (wish, not a blocker)
- **Date:** 2026-12-30 · **Task:** E05 · **Area:** Timeline navigation / audio waveform
- **What happened:** E05 went well: timestamp jump, frame/second and clip-boundary jumps, zoom, start/end
  all worked keyboard-only with no scrollbar and no mouse. However movement is between clips and edit
  points — there is no way to move between sound events/peaks visible in the waveform, which is what
  searching a stream VOD for laughs/shouts would want.
- **Impact:** minor for now ("decent enough"); finding moments relies on listening/scrubbing and markers.
- **Mouse used?** no
- **Status:** observation / wish — revisit after E06

---

## Template for new entries

```
### KF-0NN — <short title>
- **Date:** YYYY-MM-DD · **Task:** E0x/M0x/H0x/A0x · **Area:** <pane/action>
- **What happened:** ...
- **Impact:** ...
- **Mouse used?** yes/no/not specified
- **Status:** open/workaround/fixed/observation
```
