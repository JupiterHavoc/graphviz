# gvedit Development Status

## Last updated: 2026-05-20

---

## What is working

- **Interactive canvas** — nodes and edges render, are draggable, have right-click
  context menus (edit label, properties, connect, delete).
- **Edge arrowheads** — drawn at node border (lineRectBorder intersection), visible
  and using the DOT arrowhead style attribute.
- **Edge label dragging** — labels are movable.
- **Node/edge property dialogs** — full appearance, geometry, and meta tabs for
  nodes; color, style, arrowhead, weight for edges.
- **Canvas → editor write-back** — moving a node updates the DOT text in the
  editor and saves to the .gv file (150 ms debounce). Corrupt pos values
  (>10000 pts) are rejected before writing.
- **Manual layout mode** — uses nop2 (neato -n2): reads pos attrs, routes edges,
  never moves nodes. Significantly faster than full neato.
- **Auto-detect pinned positions** — when a graph with pos="x,y!" attrs is loaded,
  the layout dropdown automatically switches to "manual".
- **Layout switch warning** — switching from manual to a computed engine while
  pinned positions exist prompts for confirmation.
- **ImageViewer** — SVG preview widget reuses its subwindow across renders; SVG
  bytes are cached in memory (no temp-file dependency).
- **GVC context cleanup** — gvFreeLayout() called before agclose() in all paths.
- **Re-entrancy guard** — m_rendering flag in drawGraph() prevents concurrent calls.
- **DPI=96** — set on graph before gvLayout so SVG viewBox matches screen resolution.
- **Diagnostic logging** — doPreview() writes gvedit_debug.svg + gvedit_debug.log
  to C:\Temp on each render (remove once scale bug is confirmed fixed).
- **Standalone DLL bundle** — all MSYS2 transitive DLL deps copied next to
  gvedit.exe; runs without MSYS2 on PATH.
- **Remembered file dialog folder** — last-used dir saved in QSettings; defaults
  to Documents on first run.
- **Close / Close All in File menu** — close active or all MDI subwindows with
  save prompts.

---

## What is broken / unverified

### 1. Scale/DPI — unconfirmed
DPI=96 fix was applied but visual result not yet confirmed by user. The
diagnostic log (C:\Temp\gvedit_debug.svg) should be inspected after F5 to
verify the viewBox dimensions match the expected graph size.

### 2. Write-back coordinate correctness — unverified
The sanity-check guards (reject >10000 pts, reset corrupt bounding box) prevent
cascading corruption, but the underlying transform correctness after nop2 has
not been visually confirmed. Need to: drag a node, save, reload, check pos= values
are stable across multiple F5 cycles.

### 4. Canvas changes auto-save to disk — incorrect

`GraphCanvas::writeBack()` calls `graphWindow->save()` unconditionally after every
node drag or property change (150 ms debounce). This bypasses the user's explicit
save intent. Correct behaviour:

- `writeBack()` updates `m_originalDot` and emits `dotUpdated()` → MdiChild
  text editor updates (already works).
- `writeBack()` must NOT call `graphWindow->save()`.
- The MdiChild `document()->setModified(true)` should be triggered instead so
  the title bar asterisk [*] appears (MdiChild already has the `documentWasModified`
  slot wired to `QTextDocument::contentsChange`).
- The file must only be written when the user explicitly chooses File > Save or
  File > Save As.

Fix location: `GraphCanvas::writeBack()` — remove or guard the `graphWindow->save()`
call at the end of the function (cmd/gvedit/graphcanvas.cpp, end of writeBack()).

### 3. White screen on second F5 — status unknown
The gvFreeLayout fix was applied and the re-entrancy guard added. Not yet
confirmed fixed since user hasn't tested repeated F5 with the new build.

---

## Architecture (as implemented)

```
CFrmSettings::drawGraph()
  └─ [warn if switching from manual with pinned positions]
  └─ createLayout()         — agmemread(), strip pos (non-manual) or validate/nop2
  └─ renderLayout()         — optional gvRenderFilename() to file
       └─ doPreview()       — gvRenderData() → QByteArray → loadPreview()
                            — loadInteractive(graph) → GraphCanvas::loadGraph()
  └─ gvFreeLayout() + agclose() + graph=nullptr
```

---

## Files modified (gvedit subsystem)

| File | Summary of changes |
|------|-------------------|
| `cmd/gvedit/csettings.cpp` | nop2 for manual, DPI=96, re-entrancy guard, pos auto-detect, layout warning, null guards, diagnostic logging |
| `cmd/gvedit/csettings.h` | m_rendering member |
| `cmd/gvedit/graphcanvas.cpp` | lineRectBorder arrowhead fix, bb/pos sanity checks |
| `cmd/gvedit/imageviewer.cpp` | diagnostic logging in loadSVG |
| `cmd/gvedit/mainwindow.cpp` | remembered dir, fixed Open filter, Close/CloseAll in File menu |
| `cmd/gvedit/mdichild.cpp` | remembered dir in saveAs |

## Git
Last commit: `1c8088132` — "gvedit: fix arrowheads, layout sync, write-back corruption, DLL deps, UX polish"
