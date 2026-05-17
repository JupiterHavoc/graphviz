/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/

#include "graphcanvas.h"
#include "mainwindow.h"
#include "mdichild.h"

#include <QCloseEvent>
#include <QDir>
#include <QTimer>
#include <QFile>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QMdiSubWindow>
#include <QPainter>
#include <QTemporaryFile>
#include <QToolBar>
#include <QtWidgets>

// Graphviz internal layout accessors: ND_coord, ND_width, ND_height, GD_bb.
#include <common/types.h>

#include <cmath>
#include <cstdio>
#include <cstring>

// ── NodeItem ──────────────────────────────────────────────────────────────

NodeItem::NodeItem(const QString &name, const QString &label,
                   qreal width, qreal height, QGraphicsItem *parent)
    : QGraphicsItem(parent), m_name(name), m_label(label),
      m_width(width), m_height(height)
{
    setFlags(ItemIsMovable | ItemSendsGeometryChanges | ItemIsSelectable);
    setZValue(1.0);
}

void NodeItem::addEdge(EdgeItem *edge) {
    m_edges.append(edge);
}

QRectF NodeItem::boundingRect() const {
    return QRectF(0, 0, m_width, m_height);
}

void NodeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QColor fill = isSelected() ? QColor(0xAD, 0xD8, 0xE6)  // light blue when selected
                                     : QColor(0xFF, 0xFF, 0xCC);  // light yellow at rest
    painter->setBrush(fill);
    painter->setPen(QPen(Qt::black, 1.5));
    painter->drawRoundedRect(boundingRect(), 4.0, 4.0);
    painter->setPen(Qt::black);
    painter->drawText(boundingRect(), Qt::AlignCenter | Qt::TextWordWrap, m_label);
}

QVariant NodeItem::itemChange(GraphicsItemChange change, const QVariant &value) {
    if (change == ItemPositionHasChanged) {
        for (EdgeItem *edge : std::as_const(m_edges))
            edge->updatePos();
    }
    return QGraphicsItem::itemChange(change, value);
}

// ── EdgeItem ──────────────────────────────────────────────────────────────

EdgeItem::EdgeItem(NodeItem *tail, NodeItem *head, QGraphicsItem *parent)
    : QGraphicsItem(parent), m_tail(tail), m_head(head)
{
    setZValue(0.0);
    updatePos();
}

void EdgeItem::updatePos() {
    prepareGeometryChange();
    const QPointF p1 = m_tail->mapToScene(m_tail->boundingRect().center());
    const QPointF p2 = m_head->mapToScene(m_head->boundingRect().center());
    m_line = QLineF(p1, p2);
}

QRectF EdgeItem::boundingRect() const {
    // Pad enough to contain the arrowhead.
    const qreal pad = kArrowSize + 2.0;
    return QRectF(m_line.p1(), m_line.p2()).normalized().adjusted(-pad, -pad, pad, pad);
}

void EdgeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    if (m_line.length() < 1.0)
        return; // self-loop or degenerate — skip

    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(Qt::darkGray, 1.2));
    painter->drawLine(m_line);

    // Arrowhead at the head end: a small filled triangle pointing along the line.
    const double angle = std::atan2(-m_line.dy(), m_line.dx());
    const double arrowAngle = M_PI / 7.0; // half-angle of the arrowhead cone

    const QPointF tip = m_line.p2();
    const QPointF left(tip.x() - kArrowSize * std::cos(angle - arrowAngle),
                       tip.y() + kArrowSize * std::sin(angle - arrowAngle));
    const QPointF right(tip.x() - kArrowSize * std::cos(angle + arrowAngle),
                        tip.y() + kArrowSize * std::sin(angle + arrowAngle));

    painter->setBrush(Qt::darkGray);
    painter->setPen(Qt::NoPen);
    painter->drawPolygon(QPolygonF() << tip << left << right);
}

// ── helpers ───────────────────────────────────────────────────────────────

// Write 'g' to a temp file and return the DOT text, or an empty string on error.
static QString graphToDotString(Agraph_t *g) {
    QString result;
    QTemporaryFile tf;
    tf.setAutoRemove(false);
    if (!tf.open())
        return result;
    const QString filePath = tf.fileName();
    tf.close(); // release Qt's handle before fopen touches the same file
    if (FILE *fp = fopen(filePath.toUtf8().constData(), "w")) {
        agwrite(g, fp);
        fclose(fp);
        QFile rf(filePath);
        if (rf.open(QIODevice::ReadOnly))
            result = QString::fromUtf8(rf.readAll());
    }
    QFile::remove(filePath);
    return result;
}

// ── GraphCanvas ───────────────────────────────────────────────────────────

GraphCanvas::GraphCanvas(QWidget *parent) : QMainWindow(parent) {
    m_scene = new QGraphicsScene(this);
    m_view = new QGraphicsView(m_scene, this);
    m_view->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    m_view->setDragMode(QGraphicsView::RubberBandDrag);
    setCentralWidget(m_view);

    QToolBar *tb = addToolBar(tr("Canvas"));
    QAction *syncAct = tb->addAction(tr("Sync to Editor"));
    connect(syncAct, &QAction::triggered, this, &GraphCanvas::syncToEditor);

    setWindowTitle(tr("Interactive Canvas"));
    setWindowIcon(QIcon(QStringLiteral(":/images/icon.png")));
    resize(640, 480);
}

void GraphCanvas::loadGraph(Agraph_t *g) {
    m_scene->clear();
    m_nodeItems.clear();
    m_originalDot.clear();

    if (!g || !AGDATA(g))
        return;

    // Snapshot the current DOT (may include layout attrs written by the engine).
    m_originalDot = graphToDotString(g);

    // ── Bounding box (Graphviz points, Y-up) ─────────────────────────────
    const boxf bb = GD_bb(g);
    m_bbLLx = bb.LL.x;
    m_bbURy = bb.UR.y;
    const double sceneW = bb.UR.x - bb.LL.x;
    const double sceneH = bb.UR.y - bb.LL.y;
    m_scene->setSceneRect(-10.0, -10.0, sceneW + 20.0, sceneH + 20.0);

    // ── Nodes ─────────────────────────────────────────────────────────────
    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        if (!AGDATA(n))
            continue;

        const pointf coord = ND_coord(n);
        const double w = ND_width(n) * 72.0;  // inches → points
        const double h = ND_height(n) * 72.0;

        // Graphviz Y is up; Qt scene Y is down.
        // Node is placed so its center maps to (coord.x - bb.LL.x, bb.UR.y - coord.y).
        const double sx = coord.x - bb.LL.x - w / 2.0;
        const double sy = bb.UR.y - coord.y  - h / 2.0;

        const QString nodeName = QString::fromUtf8(agnameof(n));

        char labelKey[] = "label";
        char *labelVal = agget(n, labelKey);
        // "\N" is Graphviz's sentinel meaning "use the node name as label"
        const QString label =
            (labelVal && labelVal[0] != '\0' && std::strcmp(labelVal, "\\N") != 0)
                ? QString::fromUtf8(labelVal)
                : nodeName;

        NodeItem *item = new NodeItem(nodeName, label, w, h);
        item->setPos(sx, sy);
        m_scene->addItem(item);
        m_nodeItems[nodeName] = item;
    }

    // ── Edges (outgoing only — avoids double-counting in directed graphs) ─
    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) {
            const QString tailName = QString::fromUtf8(agnameof(agtail(e)));
            const QString headName = QString::fromUtf8(agnameof(aghead(e)));
            NodeItem *tail = m_nodeItems.value(tailName);
            NodeItem *head = m_nodeItems.value(headName);
            if (!tail || !head || tail == head)
                continue; // missing endpoint or self-loop
            EdgeItem *edge = new EdgeItem(tail, head);
            m_scene->addItem(edge);
            tail->addEdge(edge);
            head->addEdge(edge);
        }
    }

    m_view->fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
}

void GraphCanvas::syncToEditor() {
    if (m_originalDot.isEmpty() || !graphWindow)
        return;

    // Re-parse snapshot into a fresh graph (no layout data needed for write-back).
    const QByteArray dotBytes = m_originalDot.toUtf8();
    Agraph_t *g = agmemread(dotBytes.constData());
    if (!g)
        return;

    // Declare the pos attribute so agset can write to it on each node.
    char posKey[]     = "pos";
    char posDefault[] = "";
    agattr(g, AGNODE, posKey, posDefault);

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        const QString nm = QString::fromUtf8(agnameof(n));
        const NodeItem *item = m_nodeItems.value(nm);
        if (!item)
            continue;

        // Item center in scene coords (accounts for any drag offset).
        const QPointF center = item->mapToScene(item->boundingRect().center());

        // Inverse of the load transform: scene → Graphviz points.
        const double gvX = center.x() + m_bbLLx;
        const double gvY = m_bbURy - center.y();

        // "!" suffix pins the node so force-directed engines respect the position.
        const QByteArray posBytes =
            QStringLiteral("%1,%2!")
                .arg(gvX, 0, 'f', 2)
                .arg(gvY, 0, 'f', 2)
                .toLatin1();
        agset(n, posKey, posBytes.constData());
    }

    const QString result = graphToDotString(g);
    agclose(g);

    if (!result.isEmpty())
        emit dotUpdated(result);
}

void GraphCanvas::closeEvent(QCloseEvent *event) {
    event->accept();
    if (!graphWindow)
        return;
    if (subWindowRef)
        graphWindow->parentFrm->mdiArea->removeSubWindow(subWindowRef);
    MdiChild *gw = graphWindow;
    graphWindow = nullptr; // prevent re-entry
    // Defer the unique_ptr reset: canvasFrm = nullptr destroys *this, so it
    // must not happen until after Qt finishes unwinding this close event.
    QTimer::singleShot(0, [gw]() { gw->canvasFrm = nullptr; });
}
