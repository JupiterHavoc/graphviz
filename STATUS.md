# gvedit Development Status

## Last updated: 2026-05-21

---

## What is working

- **Interactive canvas** — nodes and edges render, are draggable, have right-click
  context menus (edit label, properties, connect, delete).
- **Edge arrowheads** — drawn at node border (lineRectBorder intersection), visible
  and using the DOT arrowhead style attribute.
- **Edge label dragging** — labels are movable.
- **Node/edge property dialogs** — full appearance, geometry, and meta tabs for
  nodes; color, style, arrowhead, weight for edges.
- **record/Mrecord canvas rendering** — pipe-separated fields drawn with divider
  lines; port syntax stripped; nested braces unwrapped; rounded corners for Mrecord.
- **Canvas → editor write-back** — moving a node updates the DOT text in the
  editor immediately (150 ms debounce). pos values outside ±10000 pts are rejected.
  Width/height are never written back (layout engine owns those values).
- **No auto-save** — canvas changes update only the in-memory editor text and set
  the modified flag ([*] in title). File is written only on explicit File > Save.
- **Modified indicator** — title bar [*] asterisk appears after any canvas change;
  closing a modified document prompts to save.
- **Manual layout mode** — uses nop2 (neato -n2): reads pos attrs, routes edges,
  never moves nodes. Significantly faster than full neato.
- **Engine switching** — engine dropdown is respected exactly; no auto-switch on
  file open. Engine only switches to manual when user explicitly drags a node
  (m_userMovedNode session flag) and confirms the prompt.
- **Layout switch warning** — only shown when the user has actually dragged nodes
  in the current session (m_userMovedNode=true), not from pre-existing pos= in file.
- **ImageViewer** — SVG preview widget reuses its subwindow across renders; SVG
  bytes are cached in memory (no temp-file dependency).
- **GVC context cleanup** — gvFreeLayout() called before agclose() in all paths.
- **Re-entrancy guard** — m_rendering flag in drawGraph() prevents concurrent calls.
- **DPI=96** — set on graph before gvLayout so SVG viewBox matches screen resolution.
  Confirmed: preview and canvas both render at correct scale.
- **Write-back coordinate stability** — dragging a node then pressing F5 three times
  with manual/nop2 produces no position drift. Confirmed stable.
- **No white screen on repeated F5** — gvFreeLayout() ordering and m_rendering guard
  confirmed working across three successive renders.
- **Standalone DLL bundle** — all MSYS2 transitive DLL deps copied next to
  gvedit.exe; runs without MSYS2 on PATH.
- **Remembered file dialog folder** — last-used dir saved in QSettings; defaults
  to Documents on first run.
- **Close / Close All in File menu** — close active or all MDI subwindows with
  save prompts.

---

## What is broken / unverified

No confirmed bugs at this time. Known gaps and deferred features below.

---

## Deferred / not yet implemented

### A. record/Mrecord vertical sub-cell layout
Horizontal field splitting (`{A | B | C}`) works. Nested braces that flip to
vertical orientation (`{A | {B | C} | D}`) strip the inner braces to plain text
rather than rendering vertically stacked sub-cells.

### B. Canvas new-node / new-edge creation UI
File > New creates an empty MdiChild but there is no point-and-click UI to add
nodes or edges. Users must write DOT text first and press F5.

### C. Canvas undo/redo
Node drags and property changes have no undo stack on the canvas. QTextEdit undo
in the editor panel is the only available undo.

---

## Architecture (as implemented)

```
CFrmSettings::drawGraph()
  └─ [warn if user moved nodes this session and is switching away from manual]
  └─ createLayout()         — agmemread(), strip pos (non-manual) or nop2 (manual)
  └─ renderLayout()         — optional gvRenderFilename() to file
       └─ doPreview()       — gvRenderData() → QByteArray → loadPreview()
                            — loadInteractive(graph) → GraphCanvas::loadGraph()
  └─ gvFreeLayout() + agclose() + graph=nullptr
```

## Key invariants

- `gvFreeLayout()` MUST be called before `agclose()` — GVC context invariant.
- `EdgeLabelItem::detach()` before `m_scene->clear()` — use-after-free prevention.
- `m_rendering` guard in `drawGraph()` — prevents re-entrant render calls.
- `writeBack()` never calls `save()` — disk writes only on explicit user action.
- `width`/`height` never written back — layout engine owns node dimensions.
- `m_userMovedNode` session flag — only true after actual user drag; resets on
  new canvas (new file). Controls engine-switch prompt and warning dialog.

---

## Files modified (gvedit subsystem)

| File | Summary of changes |
|------|-------------------|
| `cmd/gvedit/csettings.cpp` | nop2 for manual, DPI=96, re-entrancy guard, session-aware layout warning, engine switching fix |
| `cmd/gvedit/csettings.h` | m_rendering member |
| `cmd/gvedit/graphcanvas.cpp` | arrowheads, record/Mrecord rendering, bb/pos sanity checks, write-back fixes, m_userMovedNode |
| `cmd/gvedit/graphcanvas.h` | m_userHasMoved, m_userMovedNode, m_loading members |
| `cmd/gvedit/imageviewer.cpp` | SVG caching, fitToViewport |
| `cmd/gvedit/mainwindow.cpp` | remembered dir, fixed Open filter, Close/CloseAll in File menu |
| `cmd/gvedit/mdichild.cpp` | remembered dir, onDotUpdated slot (modified flag after canvas write-back) |
| `cmd/gvedit/mdichild.h` | onDotUpdated slot declaration |

## Git
Last commit: `e71fbae26` — "gvedit: remove diagnostic logging, update STATUS.md"
