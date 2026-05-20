/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/

#include "config.h"

#ifdef _WIN32
#include "windows.h"
#endif
#include "csettings.h"
#include "mainwindow.h"
#include "mdichild.h"
#include "qfiledialog.h"
#include "qmessagebox.h"
#include "string.h"
#include <QtWidgets>
#include <cgraph/rdr.h>
#include <cstdlib>
#include <QDateTime>
#include <qfile.h>
#include <QTextStream>
#include <string>
#include <util/gv_find_me.h>
#include <util/path.h>

extern int errorPipe(char *errMsg);

#define WIDGET(t, f) (findChild<t *>(QStringLiteral(#f)))

/// wrapper around `gv_find_me` to convert to a C++ type
static std::string find_me() {
  char *const me = gv_find_me();
  const std::string me_s = me == NULL ? "" : me;
  free(me);
  return me_s;
}

/// find an absolute path to where Gvedit auxiliary files are stored
static std::string find_share(void) {

  // find the path to the `gvedit` binary
  std::string gvedit_exe = find_me();
  if (gvedit_exe == "")
    return "";

  // assume it is of the form …/bin/gvedit[.exe] and construct
  // …/share/graphviz/gvedit

  size_t slash = gvedit_exe.rfind(PATH_SEPARATOR);
  if (slash == std::string::npos) {
    errout << "no path separator in path to self, " << gvedit_exe.c_str()
           << '\n';
    return "";
  }

  std::string bin = gvedit_exe.substr(0, slash);
  slash = bin.rfind(PATH_SEPARATOR);
  if (slash == std::string::npos) {
    errout << "no path separator in directory containing self, " << bin.c_str()
           << '\n';
    return "";
  }

  std::string install_prefix = bin.substr(0, slash);

  return install_prefix + PATH_SEPARATOR + "share" + PATH_SEPARATOR +
         "graphviz" + PATH_SEPARATOR + "gvedit";
}

bool loadAttrs(const QString &fileName, QComboBox *cbNameG, QComboBox *cbNameN,
               QComboBox *cbNameE) {
  QFile file(fileName);
  if (file.open(QIODevice::ReadOnly)) {
    QTextStream stream(&file);
    QString line;
    while (!stream.atEnd()) {
      line = stream.readLine(); // line of text excluding '\n'
      if (line.left(1) == QLatin1String(":")) {
        QString attrName;
        QStringList sl = line.split(u':');
        for (int id = 0; id < sl.count(); id++) {
          if (id == 1)
            attrName = sl[id];
          if (id == 2) {
            if (sl[id].contains(u'G'))
              cbNameG->addItem(attrName);
            if (sl[id].contains(u'N'))
              cbNameN->addItem(attrName);
            if (sl[id].contains(u'E'))
              cbNameE->addItem(attrName);
          }
        }
      }
    }
  } else {
    errout << "Could not open attribute name file \"" << fileName
           << "\" for reading\n";
    errout.flush();
    return true;
  }

  return false;
}

QString stripFileExtension(const QString &fileName) {
  // `lastIndexOf` returns -1 if not found and `left` takes a negative number to
  // mean “the entire string”, so this is a no-op if the filename has no
  // extension
  return fileName.left(fileName.lastIndexOf(u'.', fileName.size() - 1));
}

extern "C" lt_symlist_t lt_preloaded_symbols[];

CFrmSettings::CFrmSettings() {
  this->gvc = gvContextPlugins(lt_preloaded_symbols, DEMAND_LOADING);
  Ui_Dialog tempDia;
  tempDia.setupUi(this);
  graph = nullptr;
  activeWindow = nullptr;
  QString pathname;
  char *s = nullptr;
#ifndef _WIN32
  s = getenv("GVEDIT_PATH");
#endif
  if (s)
    pathname = QString::fromUtf8(s);
  else
    pathname = QString::fromStdString(find_share());

  connect(WIDGET(QPushButton, pbAdd), &QPushButton::clicked, this,
          &CFrmSettings::addSlot);
  connect(WIDGET(QPushButton, pbNew), &QPushButton::clicked, this,
          &CFrmSettings::newSlot);
  connect(WIDGET(QPushButton, pbOpen), &QPushButton::clicked, this,
          &CFrmSettings::openSlot);
  connect(WIDGET(QPushButton, pbSave), &QPushButton::clicked, this,
          &CFrmSettings::saveSlot);
  connect(WIDGET(QPushButton, btnOK), &QPushButton::clicked, this,
          &CFrmSettings::okSlot);
  connect(WIDGET(QPushButton, btnCancel), &QPushButton::clicked, this,
          &CFrmSettings::cancelSlot);
  connect(WIDGET(QPushButton, pbOut), &QPushButton::clicked, this,
          &CFrmSettings::outputSlot);
  connect(WIDGET(QPushButton, pbHelp), &QPushButton::clicked, this,
          &CFrmSettings::helpSlot);

  connect(WIDGET(QComboBox, cbScope),
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &CFrmSettings::scopeChangedSlot);
  scopeChangedSlot(0);

  if (!pathname.isEmpty()) {
    loadAttrs(pathname + QLatin1String("/attrs.txt"),
              WIDGET(QComboBox, cbNameG), WIDGET(QComboBox, cbNameN),
              WIDGET(QComboBox, cbNameE));
  }
  setWindowIcon(QIcon(QStringLiteral(":/images/icon.png")));
}

void CFrmSettings::outputSlot() {
  QString _filter = QStringLiteral("Output File(*.%1)")
                        .arg(WIDGET(QComboBox, cbExtension)->currentText());
  QString fileName = QFileDialog::getSaveFileName(this, tr("Save Graph As.."),
                                                  QStringLiteral("/"), _filter);
  if (!fileName.isEmpty())
    WIDGET(QLineEdit, leOutput)->setText(fileName);
}

void CFrmSettings::scopeChangedSlot(int id) {
  WIDGET(QComboBox, cbNameG)->setVisible(id == 0);
  WIDGET(QComboBox, cbNameN)->setVisible(id == 1);
  WIDGET(QComboBox, cbNameE)->setVisible(id == 2);
}

void CFrmSettings::addSlot() {
  QString _scope = WIDGET(QComboBox, cbScope)->currentText();
  QString _name;
  switch (WIDGET(QComboBox, cbScope)->currentIndex()) {
  case 0:
    _name = WIDGET(QComboBox, cbNameG)->currentText();
    break;
  case 1:
    _name = WIDGET(QComboBox, cbNameN)->currentText();
    break;
  case 2:
    _name = WIDGET(QComboBox, cbNameE)->currentText();
    break;
  }
  QString _value = WIDGET(QLineEdit, leValue)->text();

  if (_value.trimmed().isEmpty())
    QMessageBox::warning(this, tr("GvEdit"),
                         tr("Please enter a value for selected attribute!"),
                         QMessageBox::Ok, QMessageBox::Ok);
  else {
    QString str = _scope + QLatin1Char(u'[') + _name + QLatin1String("=\"");
    if (WIDGET(QTextEdit, teAttributes)->toPlainText().contains(str)) {
      QMessageBox::warning(this, tr("GvEdit"),
                           tr("Attribute is already defined!"), QMessageBox::Ok,
                           QMessageBox::Ok);
      return;
    }
    str = str + _value + QLatin1String("\"]");
    WIDGET(QTextEdit, teAttributes)
        ->setPlainText(WIDGET(QTextEdit, teAttributes)->toPlainText() + str +
                       QLatin1Char('\n'));
  }
}

void CFrmSettings::helpSlot() {
  QDesktopServices::openUrl(
      QUrl(QStringLiteral("http://www.graphviz.org/doc/info/attrs.html")));
}

void CFrmSettings::cancelSlot() { this->reject(); }

void CFrmSettings::okSlot() {
  saveContent();
  this->done(drawGraph());
}

void CFrmSettings::newSlot() {
  WIDGET(QTextEdit, teAttributes)->setPlainText(tr(""));
}

void CFrmSettings::openSlot() {
  QString fileName = QFileDialog::getOpenFileName(
      this, tr("Open File"), QStringLiteral("/"), tr("Text file (*.*)"));
  if (!fileName.isEmpty()) {
    QFile file(fileName);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
      QMessageBox::warning(this, tr("MDI"),
                           tr("Cannot read file %1:\n%2.")
                               .arg(fileName)
                               .arg(file.errorString()));
      return;
    }

    QTextStream in(&file);
    WIDGET(QTextEdit, teAttributes)->setPlainText(in.readAll());
  }
}

void CFrmSettings::saveSlot() {

  if (WIDGET(QTextEdit, teAttributes)->toPlainText().trimmed().isEmpty()) {
    QMessageBox::warning(this, tr("GvEdit"), tr("Nothing to save!"),
                         QMessageBox::Ok, QMessageBox::Ok);
    return;
  }

  QString fileName = QFileDialog::getSaveFileName(
      this, tr("Open File"), QStringLiteral("/"), tr("Text File(*.*)"));
  if (!fileName.isEmpty()) {

    QFile file(fileName);
    if (!file.open(QFile::WriteOnly | QFile::Text)) {
      QMessageBox::warning(this, tr("MDI"),
                           tr("Cannot write file %1:\n%2.")
                               .arg(fileName)
                               .arg(file.errorString()));
      return;
    }

    QTextStream out(&file);
    out << WIDGET(QTextEdit, teAttributes)->toPlainText();
  }
}

bool CFrmSettings::loadGraph(MdiChild *m) {
  if (graph) {
    gvFreeLayout(gvc, graph);
    agclose(graph);
    graph = nullptr;
  }
  graphData.clear();
  if (m->canvasFrm)
    m->canvasFrm->flushWriteBack();
  graphData.append(m->toPlainText());
  setActiveWindow(m);

  return true;
}

bool CFrmSettings::createLayout() {
  if (!gvc) return false;
  rdr_t rdr;
  // first attach attributes to graph
  int _pos = graphData.indexOf(tr("{"));
  graphData.replace(_pos, 1,
                    QLatin1Char('{') +
                        WIDGET(QTextEdit, teAttributes)->toPlainText());

  QByteArray bytes = graphData.toUtf8();
  rdr.data = bytes.constData();
  rdr.len = strlen(rdr.data);
  rdr.cur = 0;
  graph = agmemread(rdr.data);
  if (!graph)
    return false;
  if (agerrors()) {
    agclose(graph);
    graph = nullptr;
    return false;
  }
  Agraph_t *G = this->graph;

  // Force 96 DPI so the SVG viewBox matches screen resolution (default is 72).
  char dpiKey[] = "dpi";
  char dpiVal[] = "96";
  agattr(G, AGRAPH, dpiKey, dpiVal);
  agset(G, dpiKey, dpiVal);

  const QString layout = WIDGET(QComboBox, cbLayout)->currentText();

  char posKey[] = "pos";
  if (layout != QLatin1String("manual")) {
    // Strip any pinned positions so the engine always computes a fresh layout.
    for (Agnode_t *n = agfstnode(G); n; n = agnxtnode(G, n)) {
      char *pv = agget(n, posKey);
      if (pv && pv[0]) agset(n, posKey, const_cast<char *>(""));
    }
    gvLayout(gvc, G, layout.toUtf8().constData());
  } else {
    // "manual" layout: use nop2 (neato -n2) — reads pos attrs, only routes edges,
    // never moves nodes. Strip any obviously corrupt pos values first to prevent
    // the bounding-box cascade bug.
    for (Agnode_t *n = agfstnode(G); n; n = agnxtnode(G, n)) {
      char *pv = agget(n, posKey);
      if (pv && pv[0]) {
        double px = 0.0, py = 0.0;
        if (std::sscanf(pv, "%lf,%lf", &px, &py) == 2 &&
            (std::fabs(px) > 100000.0 || std::fabs(py) > 100000.0)) {
          agset(n, posKey, const_cast<char *>(""));
        }
      }
    }
    gvLayout(gvc, G, "nop2");
  }
  return true;
}

void CFrmSettings::doPreview() {
  if (!graph || !gvc) return;

  static int s_renderCount = 0;
  ++s_renderCount;

  const QString engine   = WIDGET(QComboBox, cbLayout)->currentText();
  const QString ts       = QDateTime::currentDateTime().toString(Qt::ISODate);
  const boxf    bb       = GD_bb(graph);
  char *dpiVal = agget(graph, const_cast<char *>("dpi"));

  // --- render log: header ---
  auto renderLog = [&](const QString &line) {
    QFile f(QStringLiteral("C:/Temp/gvedit_render.log"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
      QTextStream(&f) << line << "\n";
  };

  renderLog(QStringLiteral("\n=== doPreview() #%1 at %2 ===").arg(s_renderCount).arg(ts));
  renderLog(QStringLiteral("  engine (cbLayout): \"%1\"").arg(engine));
  renderLog(QStringLiteral("  dpi attr on graph: %1").arg(dpiVal ? dpiVal : "(null)"));
  renderLog(QStringLiteral("  GD_bb raw: LL=(%1,%2)  UR=(%3,%4)")
      .arg(bb.LL.x).arg(bb.LL.y).arg(bb.UR.x).arg(bb.UR.y));

  MdiChild *win = getActiveWindow();
  {
    ImageViewer *iv = win ? win->previewFrm.get() : nullptr;
    if (iv)
      renderLog(QStringLiteral("  ImageViewer size BEFORE loadSVG: %1x%2").arg(iv->width()).arg(iv->height()));
    else
      renderLog(QStringLiteral("  ImageViewer: not yet created"));
  }

  // Render SVG in-memory and push directly to the preview widget — no temp files.
  char *buf = nullptr;
  size_t len = 0;
  if (gvRenderData(gvc, graph, "svg", &buf, &len) == 0 && buf && len > 0) {
    // Write raw SVG to disk for inspection.
    QFile svgDbg(QStringLiteral("C:/Temp/gvedit_debug.svg"));
    if (svgDbg.open(QIODevice::WriteOnly | QIODevice::Truncate))
      svgDbg.write(buf, static_cast<qsizetype>(len));

    // Extract viewBox from SVG header
    const QString svgHead = QString::fromLatin1(buf, qMin((size_t)800, len));
    {
      const int vbIdx = svgHead.indexOf(QStringLiteral("viewBox=\""));
      QString viewBox = QStringLiteral("(not found)");
      if (vbIdx >= 0) {
        const int start = vbIdx + 9;
        const int end   = svgHead.indexOf(u'"', start);
        if (end > start) viewBox = svgHead.mid(start, end - start);
      }
      renderLog(QStringLiteral("  gvRenderData: len=%1").arg(len));
      renderLog(QStringLiteral("  SVG viewBox: \"%1\"").arg(viewBox));

      // Also log width= and height= attributes from the SVG root element
      const int wIdx = svgHead.indexOf(QStringLiteral(" width=\""));
      const int hIdx = svgHead.indexOf(QStringLiteral(" height=\""));
      if (wIdx >= 0) {
        const int s2 = wIdx + 8, e2 = svgHead.indexOf(u'"', s2);
        if (e2 > s2) renderLog(QStringLiteral("  SVG width attr: \"%1\"").arg(svgHead.mid(s2, e2-s2)));
      }
      if (hIdx >= 0) {
        const int s2 = hIdx + 9, e2 = svgHead.indexOf(u'"', s2);
        if (e2 > s2) renderLog(QStringLiteral("  SVG height attr: \"%1\"").arg(svgHead.mid(s2, e2-s2)));
      }
    }

    win->loadPreview(QByteArray(buf, static_cast<qsizetype>(len)));

    {
      ImageViewer *iv = win->previewFrm.get();
      if (iv)
        renderLog(QStringLiteral("  ImageViewer size AFTER  loadSVG: %1x%2").arg(iv->width()).arg(iv->height()));
    }
  } else {
    renderLog(QStringLiteral("  gvRenderData returned EMPTY! buf=%1 len=%2")
        .arg(reinterpret_cast<quintptr>(buf)).arg(static_cast<quint64>(len)));
    qWarning("doPreview: gvRenderData returned empty SVG (buf=%p len=%zu)", buf, len);
  }
  if (buf) gvFreeRenderData(buf);

  win->loadInteractive(graph);
  const QString layout = WIDGET(QComboBox, cbLayout)->currentText();
  if (win->canvasFrm)
    win->canvasFrm->setLayoutIndicator(layout);
}

bool CFrmSettings::renderLayout() {
  if (!graph)
    return false;
  const QString sfx      = WIDGET(QComboBox, cbExtension)->currentText();
  const QString rawName  = WIDGET(QLineEdit, leOutput)->text();

  // File output (optional — skipped when extension is NONE or no name given).
  if (!rawName.isEmpty() && sfx != QLatin1String("NONE")) {
    QString fileName = stripFileExtension(rawName) + QLatin1Char('.') + sfx;
    if (fileName != activeWindow->outputFile)
      activeWindow->outputFile = fileName;

#ifdef _WIN32
    if (!fileName.contains(u'/') && !fileName.contains(u'\\'))
#else
    if (!fileName.contains(u'/'))
#endif
    {
      QFile outf(fileName);
      if (!outf.open(QIODevice::WriteOnly)) {
        fileName = QDir::toNativeSeparators(QDir::homePath() + u'/' + fileName);
        errorPipe(QStringLiteral("Output written to %1\n").arg(fileName).toLatin1().data());
      }
    }

    if (gvRenderFilename(gvc, graph, sfx.toUtf8().constData(),
                         fileName.toUtf8().constData()))
      return false;
  }

  doPreview();  // always render SVG preview via gvRenderData()
  return true;
}

bool CFrmSettings::loadLayouts() { return false; }

bool CFrmSettings::loadRenderers() { return false; }

void CFrmSettings::refreshContent() {

  WIDGET(QComboBox, cbLayout)->setCurrentIndex(activeWindow->layoutIdx);
  WIDGET(QComboBox, cbExtension)->setCurrentIndex(activeWindow->renderIdx);
  if (!activeWindow->outputFile.isEmpty())
    WIDGET(QLineEdit, leOutput)->setText(activeWindow->outputFile);
  else
    WIDGET(QLineEdit, leOutput)
        ->setText(stripFileExtension(activeWindow->currentFile()) +
                  QLatin1Char('.') +
                  WIDGET(QComboBox, cbExtension)->currentText());

  WIDGET(QTextEdit, teAttributes)->setText(activeWindow->attributes);

  WIDGET(QLineEdit, leValue)->clear();
}

void CFrmSettings::saveContent() {
  activeWindow->layoutIdx = WIDGET(QComboBox, cbLayout)->currentIndex();
  activeWindow->renderIdx = WIDGET(QComboBox, cbExtension)->currentIndex();
  activeWindow->outputFile = WIDGET(QLineEdit, leOutput)->text();
  activeWindow->attributes = WIDGET(QTextEdit, teAttributes)->toPlainText();
}

int CFrmSettings::drawGraph() {
  if (m_rendering) return QDialog::Rejected;

  // Warn only when the user has actually dragged nodes in this session and is
  // switching away from manual — not when the file merely has pre-existing pos=.
  const QString chosenLayout = WIDGET(QComboBox, cbLayout)->currentText();
  MdiChild *activeWin = getActiveWindow();
  const bool userMovedNode = activeWin && activeWin->canvasFrm
                             && activeWin->canvasFrm->m_userMovedNode;
  if (chosenLayout != QLatin1String("manual") && userMovedNode) {
    if (QMessageBox::warning(this,
            tr("Recalculate Layout?"),
            tr("You have manually placed nodes this session.\n"
               "Switching to \"%1\" will recalculate all positions and discard them.\n\n"
               "Continue?").arg(chosenLayout),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
      return QDialog::Rejected;
    }
  }

  m_rendering = true;

  if (createLayout() && renderLayout()) {
    getActiveWindow()->settingsSet = false;
  }
  if (gvc && graph) {
    gvFreeLayout(gvc, graph);
    agclose(graph);
    graph = nullptr;
  }
  agreseterrors();

  m_rendering = false;
  return QDialog::Accepted;
}

int CFrmSettings::runSettings(MdiChild *m) {
  if (this->loadGraph(m))
    return drawGraph();

  if (m && m == getActiveWindow()) {
    if (this->loadGraph(m))
      return drawGraph();
    return QDialog::Rejected;
  }

  return showSettings(m);
}

int CFrmSettings::showSettings(MdiChild *m) {

  if (this->loadGraph(m)) {
    refreshContent();
    return this->exec();
  }
  return QDialog::Rejected;
}

void CFrmSettings::setActiveWindow(MdiChild *m) { this->activeWindow = m; }

MdiChild *CFrmSettings::getActiveWindow() { return activeWindow; }
