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
#include <QFile>
#include <QResizeEvent>
#include <QScrollArea>
#include <QTextStream>
#include <QTimer>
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

bool ImageViewer::loadSVG(const QByteArray &svgData)
{
    if (svgData.isEmpty()) return false;
    m_svgData = svgData;
    m_svgWidget->load(m_svgData);
    if (!m_svgWidget->renderer()->isValid()) { m_svgData.clear(); return false; }

    {
        QFile dbg(QStringLiteral("C:/Temp/gvedit_debug.log"));
        if (dbg.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream s(&dbg);
            const QSize vp  = m_scrollArea->viewport()->size();
            const QSize def = m_svgWidget->renderer()->defaultSize();
            s << "  ImageViewer::loadSVG — viewport=" << vp.width() << "x" << vp.height()
              << "  renderer defaultSize=" << def.width() << "x" << def.height() << "\n";
        }
    }

    QTimer::singleShot(0, this, [this]() { fitToViewport(); });
    return true;
}

void ImageViewer::fitToViewport()
{
    // Reload from cached bytes if the renderer somehow lost its content.
    if (!m_svgWidget->renderer()->isValid()) {
        if (m_svgData.isEmpty()) return;
        m_svgWidget->load(m_svgData);
        if (!m_svgWidget->renderer()->isValid()) return;
    }
    const QSize avail = m_scrollArea->viewport()->size();
    const QSize def   = m_svgWidget->renderer()->defaultSize();
    if (avail.width() <= 0 || avail.height() <= 0 || def.isEmpty()) return;
    m_svgWidget->resize(def.scaled(avail, Qt::KeepAspectRatio));
    m_svgWidget->update();
}

void ImageViewer::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    fitToViewport();
}

void ImageViewer::closeEvent(QCloseEvent *event)
{
    if (graphWindow) graphWindow->previewFrm = nullptr;
    event->accept();
}
