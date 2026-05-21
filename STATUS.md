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
  Recursive sub-cell layout (vertical flip on `{}` nesting) implemented; not yet
  visually tested.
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
- **Keyboard shortcuts** — Ctrl+W (Close), Ctrl+Shift+W (Close All), Ctrl+Q (Quit)
  added; not yet visually tested.
- **Canvas undo/redo** — QUndoStack with 7 command types: MoveNode, NodeProperty,
  EdgeProperty, CreateNode, DeleteNode, CreateEdge, DeleteEdge. Ctrl+Z/Ctrl+Y wired.
  Edit menu in canvas subwindow shows Undo/Redo with action name. Delete key deletes
  selected items. **BUG: stack clearing after ~5 steps — see open bugs below.**
- **New graph from canvas** — File > New pre-populates `digraph G {}` and auto-renders
  an empty canvas; right-click canvas to add nodes. Not yet visually tested.
- **Edge label sync** — double-clicking an EdgeLabelItem opens QInputDialog; syncs
  label= back to DOT via undo command. Not yet visually tested.

---

## What is broken / unverified

### BUG: Undo stack clears after ~5 steps
The canvas QUndoStack stops at around 5 undos despite `setUndoLimit(100)`.
Root cause unknown — the only `m_undoStack->clear()` call is in `loadGraph()`,
which fires on F5 re-render. Debug logging added (`pushUndoCommand()` wrapper +
`indexChanged` signal + file log to `C:/Temp/gvedit_undo_log.txt`); root cause
not yet confirmed. Suspected: accidental F5 keypress (canvas subwindow has focus,
F5 shortcut scope is Qt::WindowShortcut → fires on main window), OR MoveNodeCommand
skip-first-redo interaction consuming stack entries unexpectedly.

---

## Deferred / not yet implemented

### A. record/Mrecord vertical sub-cell layout (visual verification pending)
Recursive rendering implemented (`parseRecordContent` / `drawRecordCells`), but
visual correctness of nested `{A | {B | C} | D}` patterns has not been verified.

### B. Canvas new-node / new-edge UI (visual verification pending)
Right-click empty canvas → "Create Node Here" implemented. Not yet visually tested.

### C. Canvas undo/redo bug fix
See open bug above.

---

## Next session tasks (priority order)

1. **Fix undo stack clearing bug** — read `C:/Temp/gvedit_undo_log.txt` from the
   debug logging session to identify root cause. Most likely: F5 shortcut scope
   (Qt::WindowShortcut fires even when canvas is focused). Potential fix: change
   `layoutAct->setShortcut()` scope, or guard `loadGraph()` clear with a session flag.
2. **Visual test: item 5** — File > New → verify empty canvas opens, right-click
   creates node, Ctrl+Z removes it.
3. **Visual test: item 6** — record/Mrecord nested `{A | {B | C} | D}` renders
   with correct vertical sub-cells.
4. **Visual test: item 7** — double-click edge label, edit text, verify DOT
   label= updates and Ctrl+Z restores old label.
5. **Visual test: Ctrl+W / Ctrl+Shift+W / Ctrl+Q** — verify close shortcuts work.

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
- `m_undoStack->clear()` called ONLY in `loadGraph()` (triggered by F5 / Settings OK).
  `writeBack()` → `MdiChild::onDotUpdated()` → `setPlainText()` does NOT clear the
  canvas undo stack (only clears QTextEdit's internal undo).

---

## Files modified (gvedit subsystem)

| File | Summary of changes |
|------|-------------------|
| `cmd/gvedit/csettings.cpp` | nop2 for manual, DPI=96, re-entrancy guard, session-aware layout warning, engine switching fix |
| `cmd/gvedit/csettings.h` | m_rendering member |
| `cmd/gvedit/graphcanvas.cpp` | arrowheads, record/Mrecord rendering, bb/pos sanity checks, write-back fixes, m_userMovedNode, undo/redo (7 command classes), record vertical layout, edge label sync, debug logging (pushUndoCommand wrapper) |
| `cmd/gvedit/graphcanvas.h` | m_userHasMoved, m_userMovedNode, m_loading, NodeSnapshot, EdgeSnapshot, QUndoStack, 7 undo command friend declarations |
| `cmd/gvedit/imageviewer.cpp` | SVG caching, fitToViewport |
| `cmd/gvedit/mainwindow.cpp` | remembered dir, fixed Open filter, Close/CloseAll in File menu, Ctrl+W/Ctrl+Shift+W shortcuts, File > New auto-render |
| `cmd/gvedit/mdichild.cpp` | remembered dir, onDotUpdated slot (modified flag after canvas write-back), newFile() pre-populates digraph G {} |
| `cmd/gvedit/mdichild.h` | onDotUpdated slot declaration |

## Git
Last commit: `cc13417e9` — "gvedit: set undo stack limit to 100 steps"
