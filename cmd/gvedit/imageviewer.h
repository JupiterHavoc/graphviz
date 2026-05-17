/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/

#pragma once

#include <QMainWindow>
#include <QScrollArea>
#include <QtSvgWidgets/QSvgWidget>

class MdiChild;
class QMdiSubWindow;

class ImageViewer : public QMainWindow
{
    Q_OBJECT

public:
    ImageViewer();
    MdiChild      *graphWindow  = nullptr;
    QMdiSubWindow *subWindowRef = nullptr;

public slots:
    bool loadSVG(const QByteArray &svgData);

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void fitToViewport();

    QScrollArea *m_scrollArea;
    QSvgWidget  *m_svgWidget;
    QByteArray   m_svgData;   // cached SVG bytes — survives temp-file deletion
};
