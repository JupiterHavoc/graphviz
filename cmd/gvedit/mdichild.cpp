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

#include "csettings.h"
#include "mainwindow.h"
#include "mdichild.h"
#include <QSettings>
#include <QStandardPaths>
#include <QtGlobal>
#include <QtWidgets>
#include <memory>

static QString lastOpenDir() {
    return QSettings(QStringLiteral("Graphviz"), QStringLiteral("gvedit"))
        .value(QStringLiteral("lastDir"),
               QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .toString();
}
static void saveLastOpenDir(const QString &dir) {
    QSettings(QStringLiteral("Graphviz"), QStringLiteral("gvedit"))
        .setValue(QStringLiteral("lastDir"), dir);
}

MdiChild::MdiChild() {
  setAttribute(Qt::WA_DeleteOnClose);
  isUntitled = true;
  layoutIdx = 0;
  renderIdx = 0;
  preview = true;
  applyCairo = false;
  settingsSet = false;
}

void MdiChild::newFile() {
  static int sequenceNumber = 1;

  isUntitled = true;
  curFile = tr("graph%1.gv").arg(sequenceNumber++);
  setWindowTitle(curFile + QLatin1String("[*]"));

  setPlainText(QStringLiteral("digraph G {\n}\n"));
  document()->setModified(false);

  connect(document(), &QTextDocument::contentsChange, this,
          &MdiChild::documentWasModified);
}

bool MdiChild::loadFile(const QString &fileName) {
  QFile file(fileName);
  if (!file.open(QFile::ReadOnly | QFile::Text)) {
    QMessageBox::warning(
        this, tr("MDI"),
        tr("Cannot read file %1:\n%2.").arg(fileName).arg(file.errorString()));
    return false;
  }

  QTextStream in(&file);
  QApplication::setOverrideCursor(Qt::WaitCursor);
  setPlainText(in.readAll());
  QApplication::restoreOverrideCursor();

  setCurrentFile(fileName);

  connect(document(), &QTextDocument::contentsChange, this,
          &MdiChild::documentWasModified);

  return true;
}

bool MdiChild::save() {
  if (isUntitled) {
    return saveAs();
  }
  return saveFile(curFile);
}

bool MdiChild::saveAs() {
  const QString startDir = curFile.isEmpty() ? lastOpenDir()
                                             : QFileInfo(curFile).absolutePath();
  const QString fileName = QFileDialog::getSaveFileName(
      this, tr("Save As"), startDir,
      tr("Graphviz Files (*.gv *.dot);;All Files (*)"));
  if (fileName.isEmpty())
    return false;
  saveLastOpenDir(QFileInfo(fileName).absolutePath());
  return saveFile(fileName);
}

bool MdiChild::saveFile(const QString &fileName) {
  QFile file(fileName);
  if (!file.open(QFile::WriteOnly | QFile::Text)) {
    QMessageBox::warning(
        this, tr("MDI"),
        tr("Cannot write file %1:\n%2.").arg(fileName).arg(file.errorString()));
    return false;
  }

  QTextStream out(&file);
  QApplication::setOverrideCursor(Qt::WaitCursor);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  out.setCodec("UTF-8");
#endif
  out << toPlainText();
  out.flush();
  QApplication::restoreOverrideCursor();

  setCurrentFile(fileName);
  return true;
}

QString MdiChild::userFriendlyCurrentFile() { return strippedName(curFile); }

void MdiChild::closeEvent(QCloseEvent *event) {
  if (maybeSave()) {
    event->accept();
  } else {
    event->ignore();
  }
}

void MdiChild::documentWasModified() {
  setWindowModified(document()->isModified());
}

bool MdiChild::maybeSave() {
  if (document()->isModified()) {
    QMessageBox::StandardButton ret;
    ret = QMessageBox::warning(this, tr("MDI"),
                               tr("'%1' has been modified.\n"
                                  "Do you want to save your changes?")
                                   .arg(userFriendlyCurrentFile()),
                               QMessageBox::Save | QMessageBox::Discard |
                                   QMessageBox::Cancel);
    if (ret == QMessageBox::Save)
      return save();
    if (ret == QMessageBox::Cancel)
      return false;
  }
  return true;
}

void MdiChild::setCurrentFile(const QString &fileName) {
  curFile = QFileInfo(fileName).canonicalFilePath();
  isUntitled = false;
  document()->setModified(false);
  setWindowModified(false);
  setWindowTitle(userFriendlyCurrentFile() + QLatin1String("[*]"));
}

QString MdiChild::strippedName(const QString &fullFileName) {
  return QFileInfo(fullFileName).fileName();
}

bool MdiChild::loadPreview(const QByteArray &svgData) {
  if (previewFrm == nullptr) {
    previewFrm = std::make_unique<ImageViewer>();
    previewFrm->graphWindow = this;
    QMdiSubWindow *s = parentFrm->mdiArea->addSubWindow(previewFrm.get());
    s->resize(600, 400);
    s->move(parentFrm->mdiArea->subWindowList().count() * 5,
            parentFrm->mdiArea->subWindowList().count() * 5);
    previewFrm->subWindowRef = s;
  }
  bool rv = previewFrm->loadSVG(svgData);
  if (rv)
    previewFrm->show();
  return rv;
}

void MdiChild::onDotUpdated(const QString &dot) {
  // QTextEdit::setPlainText() resets document()->modified to false, so we
  // must re-assert the modified flag after the call.
  setPlainText(dot);
  document()->setModified(true);
  setWindowModified(true);
}

void MdiChild::loadInteractive(Agraph_t *g) {
  bool isNewCanvas = (canvasFrm == nullptr);
  if (isNewCanvas) {
    canvasFrm = std::make_unique<GraphCanvas>();
    canvasFrm->graphWindow = this;
    QMdiSubWindow *s = parentFrm->mdiArea->addSubWindow(canvasFrm.get());
    s->resize(640, 480);
    s->move(parentFrm->mdiArea->subWindowList().count() * 5,
            parentFrm->mdiArea->subWindowList().count() * 5);
    canvasFrm->subWindowRef = s;
    connect(canvasFrm.get(), &GraphCanvas::dotUpdated,
            this, &MdiChild::onDotUpdated);
    connect(canvasFrm.get(), &GraphCanvas::requestManualLayout,
            this, &MdiChild::onRequestManualLayout);
  }
  canvasFrm->loadGraph(g, isNewCanvas);
  canvasFrm->show();
}

bool MdiChild::firstTime() { return settingsSet; }

void MdiChild::onRequestManualLayout() {
  if (!parentFrm) return;
  QComboBox *cb = parentFrm->settingsDialog()
                      ->findChild<QComboBox *>(QStringLiteral("cbLayout"));
  if (!cb || cb->currentText() == QStringLiteral("manual")) return;
  const auto ret = QMessageBox::question(
      parentFrm, tr("Preserve Node Positions"),
      tr("You moved a node. Switch to 'manual' layout to preserve positions "
         "when re-rendering? (uses neato with pinned positions)"),
      QMessageBox::Yes | QMessageBox::No);
  if (ret == QMessageBox::Yes) {
    const int idx = cb->findText(QStringLiteral("manual"));
    if (idx >= 0) {
      cb->setCurrentIndex(idx);
      layoutIdx = idx;
      if (canvasFrm) canvasFrm->setLayoutIndicator(QStringLiteral("manual"));
    }
  }
}
