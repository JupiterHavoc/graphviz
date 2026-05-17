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
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFormLayout>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMdiSubWindow>
#include <QPainter>
#include <QPainterPath>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolBar>
#include <QtWidgets>

// Graphviz internal layout accessors
#include <common/types.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

// ── helpers ───────────────────────────────────────────────────────────────────

static QString graphToDotString(Agraph_t *g) {
    QString result;
    QTemporaryFile tf;
    tf.setAutoRemove(false);
    if (!tf.open()) return result;
    const QString filePath = tf.fileName();
    tf.close();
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

// ── NodeItem ──────────────────────────────────────────────────────────────────

NodeItem::NodeItem(const QString &name, const QString &label,
                   qreal width, qreal height, const QString &shape,
                   GraphCanvas *canvas, QGraphicsItem *parent)
    : QGraphicsItem(parent), m_name(name), m_label(label),
      m_shape(shape), m_width(width), m_height(height), m_canvas(canvas)
{
    setFlags(ItemIsMovable | ItemSendsGeometryChanges | ItemIsSelectable);
    setZValue(1.0);
}

void NodeItem::addEdge(EdgeItem *edge)    { m_edges.append(edge);       }
void NodeItem::removeEdge(EdgeItem *edge) { m_edges.removeAll(edge);    }

QRectF NodeItem::boundingRect() const {
    return QRectF(0, 0, m_width, m_height);
}

void NodeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QColor fill = isSelected() ? QColor(0xAD, 0xD8, 0xE6)
                                     : QColor(0xFF, 0xFF, 0xCC);
    painter->setBrush(fill);
    painter->setPen(QPen(Qt::black, 1.5));

    const QRectF r  = boundingRect();
    const qreal  cx = r.center().x(), cy = r.center().y();
    const qreal  w  = r.width(),      h  = r.height();
    const QString s = nodeShape().toLower();

    if (s == QLatin1String("box")  || s == QLatin1String("rect") ||
        s == QLatin1String("rectangle") || s == QLatin1String("square")) {
        painter->drawRect(r);
    } else if (s == QLatin1String("circle")) {
        const qreal d = std::min(w, h);
        painter->drawEllipse(QRectF(cx - d / 2, cy - d / 2, d, d));
    } else if (s == QLatin1String("diamond")) {
        QPolygonF poly;
        poly << QPointF(cx, r.top()) << QPointF(r.right(), cy)
             << QPointF(cx, r.bottom()) << QPointF(r.left(), cy);
        painter->drawPolygon(poly);
    } else if (s == QLatin1String("parallelogram")) {
        const qreal sk = w * 0.2;
        QPolygonF poly;
        poly << QPointF(r.left() + sk, r.top()) << QPointF(r.right(), r.top())
             << QPointF(r.right() - sk, r.bottom()) << QPointF(r.left(), r.bottom());
        painter->drawPolygon(poly);
    } else {
        // default / ellipse
        painter->drawEllipse(r);
    }

    painter->setPen(Qt::black);
    painter->drawText(r, Qt::AlignCenter | Qt::TextWordWrap, m_label);
}

QVariant NodeItem::itemChange(GraphicsItemChange change, const QVariant &value) {
    if (change == ItemPositionChange && m_canvas && m_canvas->snapEnabled())
        return m_canvas->snapToGrid(value.toPointF());
    if (change == ItemPositionHasChanged)
        for (EdgeItem *e : std::as_const(m_edges)) e->updatePos();
    return QGraphicsItem::itemChange(change, value);
}

void NodeItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) {
    if (m_canvas) m_canvas->editNodeLabel(this);
    QGraphicsItem::mouseDoubleClickEvent(event);
}

void NodeItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
    if (!m_canvas) return;
    setSelected(true);

    QMenu menu;
    QAction *editLabelAct = menu.addAction(QStringLiteral("Edit Label..."));
    QAction *editPosAct   = menu.addAction(QStringLiteral("Edit Position..."));
    menu.addSeparator();
    QAction *connectAct   = menu.addAction(QStringLiteral("Connect to..."));
    menu.addSeparator();
    QAction *deleteAct    = menu.addAction(QStringLiteral("Delete Node"));

    QAction *chosen = menu.exec(event->screenPos());
    if (!chosen) return;

    if (chosen == editLabelAct) {
        m_canvas->editNodeLabel(this);
    } else if (chosen == editPosAct) {
        m_canvas->editNodePosition(this);
    } else if (chosen == connectAct) {
        m_canvas->startConnecting(this);
    } else if (chosen == deleteAct) {
        if (QMessageBox::question(m_canvas, QStringLiteral("Delete Node"),
                QStringLiteral("Delete node '%1'?").arg(m_name),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            // Defer so we don't delete 'this' while still inside its event handler.
            GraphCanvas *canvas = m_canvas;
            NodeItem    *self   = this;
            QTimer::singleShot(0, canvas, [canvas, self]() { canvas->deleteNode(self); });
        }
    }
}

// ── EdgeItem ──────────────────────────────────────────────────────────────────

EdgeItem::EdgeItem(NodeItem *tail, NodeItem *head,
                   GraphCanvas *canvas, QGraphicsItem *parent)
    : QGraphicsItem(parent), m_tail(tail), m_head(head), m_canvas(canvas)
{
    setFlags(ItemIsSelectable);
    setZValue(0.0);
    updatePos();
}

void EdgeItem::updatePos() {
    prepareGeometryChange();
    m_line = QLineF(m_tail->mapToScene(m_tail->boundingRect().center()),
                    m_head->mapToScene(m_head->boundingRect().center()));
}

QRectF EdgeItem::boundingRect() const {
    const qreal pad = kArrowSize + 4.0;
    return QRectF(m_line.p1(), m_line.p2()).normalized()
                  .adjusted(-pad, -pad, pad, pad);
}

QPainterPath EdgeItem::shape() const {
    QPainterPath p;
    p.moveTo(m_line.p1());
    p.lineTo(m_line.p2());
    QPainterPathStroker stroker;
    stroker.setWidth(8.0);
    return stroker.createStroke(p);
}

void EdgeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    if (m_line.length() < 1.0) return;

    painter->setRenderHint(QPainter::Antialiasing);
    const QColor col = isSelected() ? Qt::blue : Qt::darkGray;
    painter->setPen(QPen(col, 1.5));
    painter->drawLine(m_line);

    const double angle      = std::atan2(-m_line.dy(), m_line.dx());
    const double arrowAngle = M_PI / 7.0;
    const QPointF tip   = m_line.p2();
    const QPointF left (tip.x() - kArrowSize * std::cos(angle - arrowAngle),
                        tip.y() + kArrowSize * std::sin(angle - arrowAngle));
    const QPointF right(tip.x() - kArrowSize * std::cos(angle + arrowAngle),
                        tip.y() + kArrowSize * std::sin(angle + arrowAngle));
    painter->setBrush(col);
    painter->setPen(Qt::NoPen);
    painter->drawPolygon(QPolygonF() << tip << left << right);
}

void EdgeItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
    if (!m_canvas) return;
    setSelected(true);
    QMenu menu;
    QAction *delAct = menu.addAction(QStringLiteral("Delete Edge"));
    if (menu.exec(event->screenPos()) == delAct) {
        if (QMessageBox::question(m_canvas, QStringLiteral("Delete Edge"),
                QStringLiteral("Delete edge '%1' \342\206\222 '%2'?")
                    .arg(m_tail->name(), m_head->name()),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            GraphCanvas *canvas = m_canvas;
            EdgeItem    *self   = this;
            QTimer::singleShot(0, canvas, [canvas, self]() { canvas->deleteEdge(self); });
        }
    }
}

// ── CanvasView ────────────────────────────────────────────────────────────────

CanvasView::CanvasView(QGraphicsScene *scene, GraphCanvas *canvas, QWidget *parent)
    : QGraphicsView(scene, parent), m_canvas(canvas) {}

void CanvasView::mousePressEvent(QMouseEvent *event) {
    // Connecting mode: left-click picks the target node.
    if (m_canvas->m_connectingFrom && event->button() == Qt::LeftButton) {
        QGraphicsItem *item = itemAt(event->pos());
        NodeItem *target = dynamic_cast<NodeItem *>(item);
        if (target)
            m_canvas->completeEdge(target);
        else
            m_canvas->cancelConnecting();
        return;
    }
    QGraphicsView::mousePressEvent(event);
}

void CanvasView::mouseReleaseEvent(QMouseEvent *event) {
    QGraphicsView::mouseReleaseEvent(event);
    // Write back after any drag completes.
    if (event->button() == Qt::LeftButton)
        m_canvas->scheduleWriteBack();
}

void CanvasView::contextMenuEvent(QContextMenuEvent *event) {
    // If a scene item handles the event (node/edge), let it.
    QGraphicsItem *item = itemAt(event->pos());
    if (item) {
        QGraphicsView::contextMenuEvent(event);
        return;
    }
    // Empty canvas area: offer node creation.
    QMenu menu;
    QAction *createAct = menu.addAction(QStringLiteral("Create Node Here"));
    if (menu.exec(event->globalPos()) == createAct)
        m_canvas->createNodeAt(mapToScene(event->pos()));
}

void CanvasView::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape && m_canvas->m_connectingFrom) {
        m_canvas->cancelConnecting();
        return;
    }
    QGraphicsView::keyPressEvent(event);
}

// ── GraphCanvas ───────────────────────────────────────────────────────────────

GraphCanvas::GraphCanvas(QWidget *parent) : QMainWindow(parent) {
    m_scene = new QGraphicsScene(this);
    m_view  = new CanvasView(m_scene, this, this);
    m_view->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    m_view->setDragMode(QGraphicsView::RubberBandDrag);
    setCentralWidget(m_view);

    QToolBar *tb     = addToolBar(tr("Canvas"));
    QAction  *syncAct = tb->addAction(tr("Sync to Editor"));
    connect(syncAct, &QAction::triggered, this, &GraphCanvas::writeBack);

    QMenu   *viewMenu = menuBar()->addMenu(tr("View"));
    QAction *snapAct  = viewMenu->addAction(tr("Snap to Grid (20 px)"));
    snapAct->setCheckable(true);
    connect(snapAct, &QAction::toggled, this, [this](bool on) { m_snapEnabled = on; });

    setWindowTitle(tr("Interactive Canvas"));
    setWindowIcon(QIcon(QStringLiteral(":/images/icon.png")));
    resize(640, 480);
}

void GraphCanvas::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    if (m_firstShow && !m_scene->sceneRect().isEmpty()) {
        m_firstShow = false;
        QTimer::singleShot(0, this, [this]() {
            m_view->fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
        });
    }
}

void GraphCanvas::loadGraph(Agraph_t *g) {
    m_scene->clear();
    m_nodeItems.clear();
    m_edgeItems.clear();
    m_connectingFrom = nullptr;
    m_firstShow = true;

    if (!g || !AGDATA(g)) return;

    m_originalDot = graphToDotString(g);
    {
        const char *gname = agnameof(g);
        m_graphName = gname ? QString::fromUtf8(gname) : QStringLiteral("G");
        const bool dir    = agisdirected(g) != 0;
        const bool strict = agisstrict(g)   != 0;
        m_graphDesc = dir ? (strict ? Agstrictdirected   : Agdirected)
                          : (strict ? Agstrictundirected : Agundirected);
    }

    const boxf   bb    = GD_bb(g);
    m_bbLLx            = bb.LL.x;
    m_bbURy            = bb.UR.y;
    const double sceneW = bb.UR.x - bb.LL.x;
    const double sceneH = bb.UR.y - bb.LL.y;
    m_scene->setSceneRect(-10.0, -10.0, sceneW + 20.0, sceneH + 20.0);

    char shapeKey[] = "shape";
    char labelKey[] = "label";

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        if (!AGDATA(n)) continue;

        const pointf coord = ND_coord(n);
        const double w  = ND_width(n) * 72.0;
        const double h  = ND_height(n) * 72.0;
        const double sx = coord.x - bb.LL.x - w / 2.0;
        const double sy = bb.UR.y - coord.y  - h / 2.0;

        const QString nodeName = QString::fromUtf8(agnameof(n));

        char *lv = agget(n, labelKey);
        const QString label =
            (lv && lv[0] && std::strcmp(lv, "\\N") != 0)
                ? QString::fromUtf8(lv) : nodeName;

        char *sv = agget(n, shapeKey);
        const QString shape = (sv && sv[0])
            ? QString::fromUtf8(sv) : QStringLiteral("ellipse");

        NodeItem *item = new NodeItem(nodeName, label, w, h, shape, this);
        item->setPos(sx, sy);
        m_scene->addItem(item);
        m_nodeItems[nodeName] = item;
    }

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) {
            const QString tName = QString::fromUtf8(agnameof(agtail(e)));
            const QString hName = QString::fromUtf8(agnameof(aghead(e)));
            NodeItem *tail = m_nodeItems.value(tName);
            NodeItem *head = m_nodeItems.value(hName);
            if (!tail || !head || tail == head) continue;
            EdgeItem *edge = new EdgeItem(tail, head, this);
            m_scene->addItem(edge);
            m_edgeItems.append(edge);
            tail->addEdge(edge);
            head->addEdge(edge);
        }
    }

    // Defer fitInView until the widget has its real viewport size.
    if (isVisible()) {
        QTimer::singleShot(0, this, [this]() {
            m_view->fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
            m_firstShow = false;
        });
    }
}

// ── write-back ────────────────────────────────────────────────────────────────

void GraphCanvas::scheduleWriteBack() {
    if (m_writePending) return;
    m_writePending = true;
    QTimer::singleShot(150, this, &GraphCanvas::writeBack);
}

void GraphCanvas::writeBack() {
    m_writePending = false;
    if (!graphWindow) return;

    // Re-use graph-level attrs from the last known DOT; fall back to a bare graph.
    Agraph_t *g = nullptr;
    if (!m_originalDot.isEmpty()) {
        QByteArray bytes = m_originalDot.toUtf8();
        g = agmemread(bytes.constData());
    }
    if (!g) {
        std::string nameStr = m_graphName.toStdString();
        g = agopen(nameStr.data(), m_graphDesc, nullptr);
    }
    if (!g) return;

    char posKey[]     = "pos";    char posDefault[]   = "";
    char labelKey[]   = "label";  char labelDefault[]  = "\\N";
    char shapeKey[]   = "shape";  char shapeDefault[]  = "ellipse";
    agattr(g, AGNODE, posKey,   posDefault);
    agattr(g, AGNODE, labelKey, labelDefault);
    agattr(g, AGNODE, shapeKey, shapeDefault);

    // Remove graph nodes that are no longer in the scene.
    {
        QVector<Agnode_t *> toRemove;
        for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n))
            if (!m_nodeItems.contains(QString::fromUtf8(agnameof(n))))
                toRemove.append(n);
        for (Agnode_t *n : toRemove) agdelnode(g, n);
    }

    // Add/update nodes from scene.
    for (auto it = m_nodeItems.constBegin(); it != m_nodeItems.constEnd(); ++it) {
        const NodeItem *item = it.value();
        QByteArray nameBytes = it.key().toUtf8();
        Agnode_t *n = agnode(g, nameBytes.data(), 1);
        if (!n) continue;

        const QPointF center = item->mapToScene(item->boundingRect().center());
        const double gvX = center.x() + m_bbLLx;
        const double gvY = m_bbURy - center.y();
        QByteArray posBytes = QStringLiteral("%1,%2!")
            .arg(gvX, 0, 'f', 2).arg(gvY, 0, 'f', 2).toLatin1();
        agset(n, posKey, posBytes.data());

        QByteArray labelBytes = item->label().toUtf8();
        agset(n, labelKey, labelBytes.data());

        QByteArray shapeBytes = item->nodeShape().toUtf8();
        agset(n, shapeKey, shapeBytes.data());
    }

    // Replace all edges with the current scene set.
    {
        QVector<Agedge_t *> toRemove;
        for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n))
            for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e))
                toRemove.append(e);
        for (Agedge_t *e : toRemove) agdeledge(g, e);
    }
    for (EdgeItem *edge : std::as_const(m_edgeItems)) {
        QByteArray tBytes = edge->tail()->name().toUtf8();
        QByteArray hBytes = edge->head()->name().toUtf8();
        Agnode_t *t = agnode(g, tBytes.data(), 0);
        Agnode_t *h = agnode(g, hBytes.data(), 0);
        if (t && h) agedge(g, t, h, nullptr, 1);
    }

    const QString result = graphToDotString(g);
    agclose(g);

    if (result.isEmpty()) return;

    m_originalDot = result;
    emit dotUpdated(result);

    // Auto-save if the file already has an absolute path on disk.
    if (QFileInfo(graphWindow->currentFile()).isAbsolute())
        graphWindow->save();
}

// ── grid snap ─────────────────────────────────────────────────────────────────

QPointF GraphCanvas::snapToGrid(const QPointF &pos) const {
    const qreal g = m_gridSize;
    return QPointF(std::round(pos.x() / g) * g,
                   std::round(pos.y() / g) * g);
}

// ── structural operations ─────────────────────────────────────────────────────

void GraphCanvas::createNodeAt(const QPointF &scenePos) {
    QString name;
    do { name = QStringLiteral("node%1").arg(++m_nodeCounter); }
    while (m_nodeItems.contains(name));

    constexpr qreal w = 72.0, h = 36.0;
    NodeItem *item = new NodeItem(name, name, w, h,
                                  QStringLiteral("ellipse"), this);
    item->setPos(scenePos - QPointF(w / 2.0, h / 2.0));
    m_scene->addItem(item);
    m_nodeItems[name] = item;
    scheduleWriteBack();
}

void GraphCanvas::deleteNode(NodeItem *node) {
    if (!node) return;
    // Inline edge removal to avoid cascading scheduleWriteBack calls.
    const QVector<EdgeItem *> edgesCopy = node->edges();
    for (EdgeItem *e : edgesCopy) {
        e->tail()->removeEdge(e);
        e->head()->removeEdge(e);
        m_edgeItems.removeAll(e);
        m_scene->removeItem(e);
        delete e;
    }
    m_nodeItems.remove(node->name());
    m_scene->removeItem(node);
    delete node;
    scheduleWriteBack();
}

void GraphCanvas::startConnecting(NodeItem *from) {
    m_connectingFrom = from;
    m_view->viewport()->setCursor(Qt::CrossCursor);
    statusBar()->showMessage(
        tr("Click target node to connect — Escape to cancel"));
}

void GraphCanvas::cancelConnecting() {
    m_connectingFrom = nullptr;
    m_view->viewport()->setCursor(Qt::ArrowCursor);
    statusBar()->clearMessage();
}

void GraphCanvas::completeEdge(NodeItem *to) {
    NodeItem *from = m_connectingFrom;
    cancelConnecting();
    if (!from || !to || from == to) return;
    // Prevent duplicate edges.
    for (EdgeItem *e : std::as_const(m_edgeItems))
        if (e->tail() == from && e->head() == to) return;

    EdgeItem *edge = new EdgeItem(from, to, this);
    m_scene->addItem(edge);
    m_edgeItems.append(edge);
    from->addEdge(edge);
    to->addEdge(edge);
    scheduleWriteBack();
}

void GraphCanvas::deleteEdge(EdgeItem *edge) {
    if (!edge) return;
    edge->tail()->removeEdge(edge);
    edge->head()->removeEdge(edge);
    m_edgeItems.removeAll(edge);
    m_scene->removeItem(edge);
    delete edge;
    scheduleWriteBack();
}

void GraphCanvas::editNodeLabel(NodeItem *node) {
    bool ok;
    const QString newLabel = QInputDialog::getText(
        this, tr("Edit Label"), tr("Label:"),
        QLineEdit::Normal, node->label(), &ok);
    if (ok) {
        node->setLabel(newLabel);
        scheduleWriteBack();
    }
}

void GraphCanvas::editNodePosition(NodeItem *node) {
    const QPointF center = node->mapToScene(node->boundingRect().center());

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edit Position"));
    auto *form    = new QFormLayout(&dlg);

    auto *xSpin = new QDoubleSpinBox;
    xSpin->setRange(-99999.0, 99999.0);
    xSpin->setDecimals(1);
    xSpin->setValue(center.x());

    auto *ySpin = new QDoubleSpinBox;
    ySpin->setRange(-99999.0, 99999.0);
    ySpin->setDecimals(1);
    ySpin->setValue(center.y());

    form->addRow(tr("X (scene px):"), xSpin);
    form->addRow(tr("Y (scene px):"), ySpin);

    auto *btns = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(btns);

    if (dlg.exec() != QDialog::Accepted) return;

    const QPointF newCenter(xSpin->value(), ySpin->value());
    node->setPos(newCenter - node->boundingRect().center());
    for (EdgeItem *e : std::as_const(node->edges())) e->updatePos();
    scheduleWriteBack();
}

void GraphCanvas::closeEvent(QCloseEvent *event) {
    event->accept();
    if (!graphWindow) return;
    if (subWindowRef)
        graphWindow->parentFrm->mdiArea->removeSubWindow(subWindowRef);
    MdiChild *gw = graphWindow;
    graphWindow = nullptr;
    QTimer::singleShot(0, [gw]() { gw->canvasFrm = nullptr; });
}
