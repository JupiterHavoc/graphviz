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

#include "imageviewer.h"
#include "mdichild.h"
#include <QCloseEvent>
#include <QResizeEvent>
#include <QScrollArea>
#include <QtSvg/QSvgRenderer>
#include <QtSvgWidgets/QSvgWidget>
#include <QtWidgets>

ImageViewer::ImageViewer()
{
    m_svgWidget = new QSvgWidget(this);
    m_svgWidget->setMinimumSize(100, 100);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidget(m_svgWidget);
    m_scrollArea->setWidgetResizable(false);
    m_scrollArea->setAlignment(Qt::AlignCenter);
    m_scrollArea->setBackgroundRole(QPalette::Dark);
    setCentralWidget(m_scrollArea);

    setWindowTitle(tr("Preview"));
    setWindowIcon(QIcon(QStringLiteral(":/images/icon.png")));
    resize(800, 600);
}

bool ImageViewer::open(const QString &fileName)
{
    if (fileName.isEmpty()) return false;
    QFile f(fileName);
    if (!f.exists()) return false;
    m_svgWidget->load(fileName);
    if (!m_svgWidget->renderer()->isValid()) return false;

    const QSize def = m_svgWidget->renderer()->defaultSize();
    m_svgWidget->resize(def);
    return true;
}

void ImageViewer::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_svgWidget->renderer()->isValid()) {
        const QSize avail = m_scrollArea->viewport()->size();
        const QSize def   = m_svgWidget->renderer()->defaultSize();
        const QSize scaled = def.scaled(avail, Qt::KeepAspectRatio);
        m_svgWidget->resize(scaled);
    }
}

void ImageViewer::closeEvent(QCloseEvent *event)
{
    if (graphWindow) graphWindow->previewFrm = nullptr;
    event->accept();
}
