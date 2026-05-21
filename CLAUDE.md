# Claude Code Permissions

You have full permission to:
- Run any bash or shell commands needed to build, test, or debug this project
- Read and edit any files in this repository
- Execute build commands (cmake, ninja, ctest, etc.) without asking
- Kill and restart processes as needed
- Install packages via pacman in MSYS2

No need to ask for approval before running commands.

---

# Project Context: gvedit interactive canvas

## Build
```
cd /o/ToolDev/graphviz/Build
PATH="/c/msys64/mingw64/bin:$PATH" ninja cmd/gvedit/all
```
Run: `/o/ToolDev/graphviz/Build/cmd/gvedit/gvedit.exe`

## Architecture
gvedit is a Qt6 MDI application. The rendering pipeline:
```
CFrmSettings::drawGraph()
  createLayout()     — agmemread, [strip pos for non-manual], gvLayout(gvc, G, engine)
  renderLayout()     — optional gvRenderFilename to file
    doPreview()      — gvRenderData → QByteArray → MdiChild::loadPreview(QByteArray)
                     — loadInteractive(graph) → GraphCanvas::loadGraph(Agraph_t*)
  gvFreeLayout(gvc, graph) + agclose(graph) + graph=nullptr
```

## Key files (gvedit subsystem)
- `cmd/gvedit/csettings.cpp/.h` — render pipeline (createLayout, renderLayout, doPreview)
- `cmd/gvedit/graphcanvas.cpp/.h` — interactive canvas (NodeItem, EdgeItem, EdgeLabelItem, GraphCanvas)
- `cmd/gvedit/imageviewer.cpp/.h` — SVG preview (QSvgWidget, loadSVG(QByteArray))
- `cmd/gvedit/mdichild.cpp/.h` — MDI child window, owns previewFrm and canvasFrm

## Coordinate system
Graphviz: origin at bounding-box lower-left, Y up, units = points (72 pt/inch).
Qt canvas: origin at scene top-left, Y down, units = pixels (item size in points).
Transform (canvas → DOT):
  gvX = scene_center.x + m_bbLLx
  gvY = m_bbURy - scene_center.y
Transform (DOT → canvas):
  sx = coord.x - bb.LL.x - width/2
  sy = bb.UR.y - coord.y - height/2

## Known active bugs (see STATUS.md for full detail)
1. Canvas undo stack clears after ~5 steps despite setUndoLimit(100). The only
   m_undoStack->clear() is in loadGraph() (called on F5). Suspected: accidental F5
   triggering reload while canvas is active. Debug logging in place:
   pushUndoCommand() wrapper + indexChanged signal + C:/Temp/gvedit_undo_log.txt.

## Test file
`C:\Temp\canvas_test.gv` — use this for manual testing. Reset to a clean state
(no pos= or bb= attributes) before each test session to avoid corruption cascade.

## Important invariants
- gvFreeLayout() MUST be called before agclose() — without it the GVC context
  is dirty and the second gvLayout() call silently fails.
- m_scene->clear() deletes items in arbitrary order — always call
  EdgeLabelItem::detach() (sets m_edge=nullptr) before clearing the scene
  to prevent use-after-free in paint/itemChange callbacks.
- The GVC context (CFrmSettings::gvc) is created once and reused. It is NOT
  thread-safe; doPreview() must never be called re-entrantly.
- m_undoStack->clear() is called ONLY in GraphCanvas::loadGraph(). writeBack()
  updating MdiChild text does NOT clear the canvas undo stack (QTextEdit undo and
  GraphCanvas undo are separate).
- MoveNodeCommand uses skip-first-redo (m_firstRedo=true): on push(), redo() just
  calls scheduleWriteBack() without moving anything, because Qt drag has already
  moved the node. Subsequent redo() applies the saved after-positions.
