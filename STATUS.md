# gvedit Development Status

## Last updated: 2026-05-18

---

## What is working

- **Interactive canvas** — nodes and edges render, are draggable, have right-click
  context menus (edit label, properties, connect, delete).
- **Edge label dragging** — labels are movable; drag traces cleared via
  `scene()->update()` in `itemChange`.
- **Node/edge property dialogs** — full appearance, geometry, and meta tabs for
  nodes; color, style, arrowhead, weight for edges.
- **Canvas → editor write-back** — moving a node updates the DOT text in the
  editor and saves to the .gv file (150 ms debounce).
- **Manual layout mode** — user can switch to "manual" which calls neato with
  pinned positions (`pos="x,y!"`).
- **ImageViewer** — SVG preview widget reuses its subwindow across renders; SVG
  bytes are cached in memory (no temp-file dependency).
- **GVC context cleanup** — `gvFreeLayout()` is now called before `agclose()` in
  both `loadGraph()` and `drawGraph()`, preventing context corruption on repeated
  renders.
- **Single-path preview pipeline** — `doPreview()` always calls `gvRenderData()`
  in-memory; no temp files for the preview path.

---

## What is broken

### 1. Scale/DPI wrong on first render (PRIORITY)
SVG is rendered at the wrong scale — nodes are tiny and edges very thin in the
preview. The viewBox in the generated SVG does not match the expected graph
bounding box at 96 DPI screen resolution.
- Suspect: `gvRenderData()` uses a default DPI that differs from the old
  `gvRenderFilename()` path, or the graph lacks a `dpi` attribute.
- Need to log raw SVG bytes on first render and inspect the `viewBox` attribute.

### 2. White screen on second F5 (re-render)
After the first successful render, pressing F5 again produces a white/blank
preview. The `gvFreeLayout()` fix was applied but the symptom persists.
- Suspect: `gvRenderData()` returns an empty buffer on the second call, or the
  `graph` pointer is null when `doPreview()` runs on re-render.
- Need to add logging to confirm: (a) `gvFreeLayout` was called before the second
  `gvLayout`, (b) the SVG byte array returned by `gvRenderData` is non-empty.

### 3. Crash on third F5
Application crashes after the third F5 press. Likely a re-entrancy issue or
a double-free of the graph or GVC context.
- Suspect: `drawGraph()` calls `gvFreeLayout()` + `agclose()`, but if
  `doPreview()` triggers any callback (e.g., `loadInteractive()` starts a
  write-back timer that fires mid-render), the graph pointer is freed while
  still in use.

### 4. Write-back coordinate corruption (CRITICAL)
The `pos="x,y!"` values written to the .gv file grow to values in the tens of
millions after the first render+drag cycle. The `lp=` (edge label position)
values remain correct, but node positions diverge wildly.
- Root cause: `m_bbURy` is set from `GD_bb(g).UR.y` after `gvLayout`. If that
  bounding box is wrong (due to wrong scale/DPI — see bug #1), `m_bbURy` is
  wrong, and every subsequent write-back amplifies the error.
- Fix bug #1 (scale/DPI) first — a correct bounding box will fix this cascade.

---

## Architecture (as implemented)

```
CFrmSettings::drawGraph()
  └─ createLayout()         — agmemread(), strip pos (non-manual), gvLayout()
  └─ renderLayout()         — optional gvRenderFilename() to file
       └─ doPreview()       — gvRenderData() → QByteArray → loadPreview()
                            — loadInteractive(graph) → GraphCanvas::loadGraph()
  └─ gvFreeLayout() + agclose() + graph=nullptr
```

---

## Next session: two bugs to fix

### Bug A — Scale/DPI (fix first, it unblocks bug B and the write-back corruption)

The SVG viewBox rendered by `gvRenderData(gvc, graph, "svg", ...)` is at the
wrong scale. Graphviz defaults to 72 DPI; screen rendering needs 96 DPI.

**Steps:**
1. In `doPreview()`, log the first 400 bytes of `buf` before passing to
   `loadPreview()`. Inspect the `viewBox` values in the SVG header.
2. Compare against the `GD_bb(g)` values available at that point in
   `createLayout()` — print `bb.LL.x, bb.LL.y, bb.UR.x, bb.UR.y`.
3. Fix: before calling `gvLayout()` in `createLayout()`, set graph DPI:
   ```cpp
   char dpiKey[] = "dpi";  char dpiVal[] = "96";
   agattr(G, AGRAPH, dpiKey, dpiVal);
   agset(G, dpiKey, dpiVal);
   ```
   Or equivalently pass `-Gdpi=96` by setting it on the graph object.
4. Re-check the viewBox and bounding box after the fix.

### Bug B — Crash / white screen on repeated F5 (fix after bug A)

**Steps:**
1. Add a re-entrancy guard to `CFrmSettings`:
   ```cpp
   // csettings.h — add private member:
   bool m_rendering = false;

   // drawGraph() — wrap the body:
   if (m_rendering) return QDialog::Rejected;
   m_rendering = true;
   // ... existing code ...
   m_rendering = false;
   ```
2. Add null-pointer guards before every graphviz API call in `createLayout()`,
   `doPreview()`, and `drawGraph()`:
   - `if (!gvc) return false;` at the top of `createLayout()`
   - `if (!graph || !gvc) return;` at the top of `doPreview()`
   - In `drawGraph()`: only call `gvFreeLayout`/`agclose` if both `gvc` and
     `graph` are non-null
3. In `doPreview()`, add an explicit check on the returned SVG bytes before
   calling `loadPreview()`:
   ```cpp
   if (len == 0 || !buf) {
       qWarning("gvRenderData returned empty SVG on re-render");
       return;
   }
   ```
4. Confirm the crash is gone on three consecutive F5 presses.

---

## Files modified (gvedit subsystem)

| File | Summary of changes |
|------|-------------------|
| `cmd/gvedit/csettings.cpp` | gvFreeLayout, doPreview() rewrite, renderLayout() simplify |
| `cmd/gvedit/csettings.h` | doPreview() signature change |
| `cmd/gvedit/graphcanvas.cpp` | EdgeLabelItem revert, NodeItem/EdgeItem full implementation |
| `cmd/gvedit/graphcanvas.h` | Full NodeItem/EdgeItem/GraphCanvas declarations |
| `cmd/gvedit/imageviewer.cpp` | open(QString) → loadSVG(QByteArray) |
| `cmd/gvedit/imageviewer.h` | Same |
| `cmd/gvedit/mdichild.cpp` | loadPreview(QString) → loadPreview(QByteArray) |
| `cmd/gvedit/mdichild.h` | Same |

## Git
Last commit: `094d9ab3b` — "gvedit: refactor rendering pipeline, fix GVC context reuse, revert edge label drag"
