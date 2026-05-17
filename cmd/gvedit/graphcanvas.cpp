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
#include <QFileInfo>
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

#include <common/types.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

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

static QPolygonF regularPolygon(int n, const QRectF &r, double startAngle = M_PI / 2.0) {
    QPolygonF poly;
    const double cx = r.center().x(), cy = r.center().y();
    const double rx = r.width() / 2.0,  ry = r.height() / 2.0;
    for (int i = 0; i < n; ++i) {
        const double a = startAngle + 2.0 * M_PI * i / n;
        poly << QPointF(cx + rx * std::cos(a), cy - ry * std::sin(a));
    }
    return poly;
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

void NodeItem::addEdge(EdgeItem *edge)    { m_edges.append(edge);    }
void NodeItem::removeEdge(EdgeItem *edge) { m_edges.removeAll(edge); }

QRectF NodeItem::boundingRect() const { return QRectF(0, 0, m_width, m_height); }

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

    if (s == QLatin1String("box") || s == QLatin1String("rect") ||
        s == QLatin1String("rectangle") || s == QLatin1String("square")) {
        painter->drawRect(r);

    } else if (s == QLatin1String("circle")) {
        const qreal d = std::min(w, h);
        painter->drawEllipse(QRectF(cx - d/2, cy - d/2, d, d));

    } else if (s == QLatin1String("doublecircle")) {
        painter->drawEllipse(r);
        const QRectF r2 = r.adjusted(4, 4, -4, -4);
        painter->drawEllipse(r2);

    } else if (s == QLatin1String("diamond") || s == QLatin1String("mdiamond")) {
        QPolygonF p;
        p << QPointF(cx, r.top()) << QPointF(r.right(), cy)
          << QPointF(cx, r.bottom()) << QPointF(r.left(), cy);
        painter->drawPolygon(p);

    } else if (s == QLatin1String("parallelogram")) {
        const qreal sk = w * 0.2;
        QPolygonF p;
        p << QPointF(r.left()+sk, r.top()) << QPointF(r.right(), r.top())
          << QPointF(r.right()-sk, r.bottom()) << QPointF(r.left(), r.bottom());
        painter->drawPolygon(p);

    } else if (s == QLatin1String("hexagon")) {
        painter->drawPolygon(regularPolygon(6, r));

    } else if (s == QLatin1String("octagon") || s == QLatin1String("msquare")) {
        painter->drawPolygon(regularPolygon(8, r, M_PI/8.0));

    } else if (s == QLatin1String("doubleoctagon")) {
        painter->drawPolygon(regularPolygon(8, r, M_PI/8.0));
        painter->drawPolygon(regularPolygon(8, r.adjusted(4,4,-4,-4), M_PI/8.0));

    } else if (s == QLatin1String("tripleoctagon")) {
        painter->drawPolygon(regularPolygon(8, r, M_PI/8.0));
        painter->drawPolygon(regularPolygon(8, r.adjusted(4,4,-4,-4), M_PI/8.0));
        painter->drawPolygon(regularPolygon(8, r.adjusted(8,8,-8,-8), M_PI/8.0));

    } else if (s == QLatin1String("triangle")) {
        QPolygonF p;
        p << QPointF(cx, r.top()) << QPointF(r.right(), r.bottom())
          << QPointF(r.left(), r.bottom());
        painter->drawPolygon(p);

    } else if (s == QLatin1String("invtriangle")) {
        QPolygonF p;
        p << QPointF(r.left(), r.top()) << QPointF(r.right(), r.top())
          << QPointF(cx, r.bottom());
        painter->drawPolygon(p);

    } else if (s == QLatin1String("house")) {
        QPolygonF p;
        p << QPointF(cx, r.top())
          << QPointF(r.right(), r.top() + h*0.4)
          << QPointF(r.right(), r.bottom())
          << QPointF(r.left(), r.bottom())
          << QPointF(r.left(), r.top() + h*0.4);
        painter->drawPolygon(p);

    } else if (s == QLatin1String("invhouse")) {
        QPolygonF p;
        p << QPointF(r.left(), r.top())
          << QPointF(r.right(), r.top())
          << QPointF(r.right(), r.bottom() - h*0.4)
          << QPointF(cx, r.bottom())
          << QPointF(r.left(), r.bottom() - h*0.4);
        painter->drawPolygon(p);

    } else if (s == QLatin1String("trapezium")) {
        const qreal sk = w*0.2;
        QPolygonF p;
        p << QPointF(r.left()+sk, r.top()) << QPointF(r.right()-sk, r.top())
          << QPointF(r.right(), r.bottom()) << QPointF(r.left(), r.bottom());
        painter->drawPolygon(p);

    } else if (s == QLatin1String("invtrapezium")) {
        const qreal sk = w*0.2;
        QPolygonF p;
        p << QPointF(r.left(), r.top()) << QPointF(r.right(), r.top())
          << QPointF(r.right()-sk, r.bottom()) << QPointF(r.left()+sk, r.bottom());
        painter->drawPolygon(p);

    } else if (s == QLatin1String("mcircle")) {
        painter->drawEllipse(r);
        painter->drawLine(QPointF(r.left()+w*0.2, cy), QPointF(r.right()-w*0.2, cy));
        painter->drawLine(QPointF(cx, r.top()+h*0.2), QPointF(cx, r.bottom()-h*0.2));

    } else if (s == QLatin1String("star")) {
        QPolygonF p;
        for (int i = 0; i < 10; ++i) {
            const double a  = M_PI/2.0 + M_PI * i / 5.0;
            const double rr = (i % 2 == 0) ? 1.0 : 0.4;
            p << QPointF(cx + (w/2)*rr*std::cos(a), cy - (h/2)*rr*std::sin(a));
        }
        painter->drawPolygon(p);

    } else if (s == QLatin1String("cylinder")) {
        const qreal ry = h*0.15;
        painter->drawRect(QRectF(r.left(), r.top()+ry, w, h-2*ry));
        painter->drawEllipse(QRectF(r.left(), r.top(), w, 2*ry));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(QRectF(r.left(), r.bottom()-2*ry, w, 2*ry));

    } else if (s == QLatin1String("note")) {
        const qreal fold = std::min(w,h)*0.2;
        QPainterPath path;
        path.moveTo(r.left(), r.top());
        path.lineTo(r.right()-fold, r.top());
        path.lineTo(r.right(), r.top()+fold);
        path.lineTo(r.right(), r.bottom());
        path.lineTo(r.left(), r.bottom());
        path.closeSubpath();
        painter->drawPath(path);
        painter->drawLine(QPointF(r.right()-fold, r.top()), QPointF(r.right()-fold, r.top()+fold));
        painter->drawLine(QPointF(r.right()-fold, r.top()+fold), QPointF(r.right(), r.top()+fold));

    } else if (s == QLatin1String("tab")) {
        const qreal tw = w*0.35, th = h*0.2;
        QPainterPath path;
        path.moveTo(r.left(), r.top()+th);
        path.lineTo(r.left()+tw, r.top()+th);
        path.lineTo(r.left()+tw, r.top());
        path.lineTo(r.left()+tw*1.5, r.top());
        path.lineTo(r.left()+tw*1.5, r.top()+th);
        path.lineTo(r.right(), r.top()+th);
        path.lineTo(r.right(), r.bottom());
        path.lineTo(r.left(), r.bottom());
        path.closeSubpath();
        painter->drawPath(path);

    } else if (s == QLatin1String("folder")) {
        const qreal fw = w*0.4, fh = h*0.18;
        QPainterPath path;
        path.moveTo(r.left(), r.top()+fh);
        path.lineTo(r.left()+fw, r.top()+fh);
        path.lineTo(r.left()+fw*1.3, r.top());
        path.lineTo(r.right(), r.top());
        path.lineTo(r.right(), r.bottom());
        path.lineTo(r.left(), r.bottom());
        path.closeSubpath();
        painter->drawPath(path);
        painter->drawLine(QPointF(r.left(), r.top()+fh), QPointF(r.right(), r.top()+fh));

    } else if (s == QLatin1String("box3d")) {
        const qreal off = std::min(w,h)*0.15;
        painter->drawRect(r);
        QPolygonF top;
        top << QPointF(r.left(), r.top())
            << QPointF(r.left()+off, r.top()-off)
            << QPointF(r.right()+off, r.top()-off)
            << QPointF(r.right(), r.top());
        painter->drawPolygon(top);
        QPolygonF side;
        side << QPointF(r.right(), r.top())
             << QPointF(r.right()+off, r.top()-off)
             << QPointF(r.right()+off, r.bottom()-off)
             << QPointF(r.right(), r.bottom());
        painter->drawPolygon(side);

    } else if (s == QLatin1String("component")) {
        const qreal bw = w*0.2, bh = h*0.15, bg = h*0.3;
        painter->drawRect(r);
        painter->drawRect(QRectF(r.left()-bw*0.5, r.top()+bg, bw, bh));
        painter->drawRect(QRectF(r.left()-bw*0.5, r.top()+bg*2, bw, bh));

    } else if (s == QLatin1String("polygon")) {
        painter->drawPolygon(regularPolygon(4, r));

    } else if (s == QLatin1String("plain") || s == QLatin1String("none")) {
        // no border

    } else if (s == QLatin1String("underline")) {
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(QPointF(r.left(), r.bottom()), QPointF(r.right(), r.bottom()));

    } else if (s == QLatin1String("ellipse") || s.isEmpty()) {
        painter->drawEllipse(r);

    } else {
        // all bio shapes and unrecognised → rectangle
        painter->drawRect(r);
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
    QAction *editShapeAct = menu.addAction(QStringLiteral("Edit Shape..."));
    QAction *editPosAct   = menu.addAction(QStringLiteral("Edit Position..."));
    menu.addSeparator();
    QAction *connectAct   = menu.addAction(QStringLiteral("Connect to..."));
    menu.addSeparator();
    QAction *deleteAct    = menu.addAction(QStringLiteral("Delete Node"));

    QAction *chosen = menu.exec(event->screenPos());
    if (!chosen) return;

    if (chosen == editLabelAct) {
        m_canvas->editNodeLabel(this);
    } else if (chosen == editShapeAct) {
        m_canvas->editNodeShape(this);
    } else if (chosen == editPosAct) {
        m_canvas->editNodePosition(this);
    } else if (chosen == connectAct) {
        m_canvas->startConnecting(this);
    } else if (chosen == deleteAct) {
        const QString display = m_label.isEmpty() ? m_name : m_label;
        if (QMessageBox::question(m_canvas, QStringLiteral("Delete Node"),
                QStringLiteral("Delete node ‘%1’?").arg(display),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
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
    const qreal pad = kArrowSize + std::max(m_penwidth, 1.0) + 4.0;
    return QRectF(m_line.p1(), m_line.p2()).normalized().adjusted(-pad,-pad,pad,pad);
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

    QColor edgeCol(m_color.isEmpty() ? QStringLiteral("black") : m_color);
    if (!edgeCol.isValid()) edgeCol = Qt::darkGray;
    const QColor col = isSelected() ? Qt::blue : edgeCol;

    QPen pen(col, m_penwidth);
    pen.setCapStyle(Qt::FlatCap);
    if (m_style == QLatin1String("dashed")) {
        pen.setStyle(Qt::DashLine);
    } else if (m_style == QLatin1String("dotted")) {
        pen.setStyle(Qt::DotLine);
    } else if (m_style == QLatin1String("bold")) {
        pen.setWidthF(m_penwidth * 2.5);
    }
    painter->setPen(pen);
    painter->drawLine(m_line);

    const double angle = std::atan2(-m_line.dy(), m_line.dx());
    const bool fwd = (m_arrowdir != QLatin1String("none") &&
                      m_arrowdir != QLatin1String("back"));
    const bool bwd = (m_arrowdir == QLatin1String("both") ||
                      m_arrowdir == QLatin1String("back"));

    if (fwd) drawArrowTip(painter, m_line.p2(), angle, m_arrowhead, col);
    if (bwd) drawArrowTip(painter, m_line.p1(), angle + M_PI, m_arrowhead, col);

    if (!m_label.isEmpty()) {
        const QPointF mid = m_line.center();
        painter->setPen(Qt::black);
        painter->drawText(QRectF(mid.x()-40, mid.y()-12, 80, 24), Qt::AlignCenter, m_label);
    }
}

void EdgeItem::drawArrowTip(QPainter *painter, const QPointF &tip,
                              double angle, const QString &style,
                              const QColor &col) const {
    const double aa = M_PI / 7.0;
    const QPointF L(tip.x() - kArrowSize*std::cos(angle - aa),
                    tip.y() + kArrowSize*std::sin(angle - aa));
    const QPointF R(tip.x() - kArrowSize*std::cos(angle + aa),
                    tip.y() + kArrowSize*std::sin(angle + aa));
    const QString st = style.toLower();

    if (st == QLatin1String("none")) {
        return;
    } else if (st == QLatin1String("dot")) {
        const double r = kArrowSize*0.4;
        const QPointF c(tip.x() - kArrowSize*std::cos(angle),
                        tip.y() + kArrowSize*std::sin(angle));
        painter->setPen(QPen(col, 1.5));
        painter->setBrush(col);
        painter->drawEllipse(c, r, r);
    } else if (st == QLatin1String("odot")) {
        const double r = kArrowSize*0.4;
        const QPointF c(tip.x() - kArrowSize*std::cos(angle),
                        tip.y() + kArrowSize*std::sin(angle));
        painter->setPen(QPen(col, 1.5));
        painter->setBrush(Qt::white);
        painter->drawEllipse(c, r, r);
    } else if (st == QLatin1String("empty") || st == QLatin1String("open")) {
        painter->setPen(QPen(col, 1.5));
        painter->setBrush(Qt::white);
        painter->drawPolygon(QPolygonF() << tip << L << R);
    } else if (st == QLatin1String("inv")) {
        const QPointF base(tip.x() - 2*kArrowSize*std::cos(angle),
                           tip.y() + 2*kArrowSize*std::sin(angle));
        painter->setBrush(col);
        painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << base << L << R);
    } else if (st == QLatin1String("diamond")) {
        const QPointF far(tip.x() - 2*kArrowSize*std::cos(angle),
                          tip.y() + 2*kArrowSize*std::sin(angle));
        painter->setBrush(col);
        painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << tip << L << far << R);
    } else if (st == QLatin1String("box")) {
        const QPointF BL(L.x() - kArrowSize*std::cos(angle),
                         L.y() + kArrowSize*std::sin(angle));
        const QPointF BR(R.x() - kArrowSize*std::cos(angle),
                         R.y() + kArrowSize*std::sin(angle));
        painter->setBrush(col);
        painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << tip << L << BL << BR << R);
    } else if (st == QLatin1String("vee") || st == QLatin1String("curve") ||
               st == QLatin1String("icurve")) {
        painter->setPen(QPen(col, 1.5));
        painter->setBrush(Qt::NoBrush);
        painter->drawPolyline(QPolygonF() << L << tip << R);
    } else if (st == QLatin1String("tee")) {
        painter->setPen(QPen(col, 2.0));
        painter->drawLine(L, R);
    } else if (st == QLatin1String("crow")) {
        const QPointF far(tip.x() - kArrowSize*std::cos(angle),
                          tip.y() + kArrowSize*std::sin(angle));
        painter->setPen(QPen(col, 1.5));
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(tip, L);
        painter->drawLine(tip, R);
        painter->drawLine(far, L);
        painter->drawLine(far, R);
    } else {
        // normal / default
        painter->setBrush(col);
        painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << tip << L << R);
    }
}

void EdgeItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
    if (!m_canvas) return;
    setSelected(true);
    QMenu menu;
    QAction *propsAct = menu.addAction(QStringLiteral("Properties..."));
    menu.addSeparator();
    QAction *delAct   = menu.addAction(QStringLiteral("Delete Edge"));
    QAction *chosen   = menu.exec(event->screenPos());
    if (!chosen) return;
    if (chosen == propsAct) {
        m_canvas->editEdgeProperties(this);
    } else if (chosen == delAct) {
        const QString tLabel = m_tail->label().isEmpty() ? m_tail->name() : m_tail->label();
        const QString hLabel = m_head->label().isEmpty() ? m_head->name() : m_head->label();
        if (QMessageBox::question(m_canvas, QStringLiteral("Delete Edge"),
                QStringLiteral("Delete edge ‘%1’ → ‘%2’?")
                    .arg(tLabel, hLabel),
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
    if (m_canvas->m_connectingFrom && event->button() == Qt::LeftButton) {
        QGraphicsItem *item = itemAt(event->pos());
        NodeItem *target = dynamic_cast<NodeItem *>(item);
        if (target) m_canvas->completeEdge(target);
        else        m_canvas->cancelConnecting();
        return;
    }
    QGraphicsView::mousePressEvent(event);
}

void CanvasView::mouseReleaseEvent(QMouseEvent *event) {
    QGraphicsView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton)
        m_canvas->scheduleWriteBack();
}

void CanvasView::contextMenuEvent(QContextMenuEvent *event) {
    QGraphicsItem *item = itemAt(event->pos());
    if (item) {
        QGraphicsView::contextMenuEvent(event);
        return;
    }
    QMenu menu;
    QAction *createAct   = menu.addAction(QStringLiteral("Create Node Here"));
    menu.addSeparator();
    QAction *snapAct     = menu.addAction(QStringLiteral("Snap to Grid"));
    snapAct->setCheckable(true);
    snapAct->setChecked(m_canvas->snapEnabled());
    QAction *gridSizeAct = menu.addAction(QStringLiteral("Set Grid Size..."));

    QAction *chosen = menu.exec(event->globalPos());
    if (!chosen) return;
    if (chosen == createAct) {
        m_canvas->createNodeAt(mapToScene(event->pos()));
    } else if (chosen == snapAct) {
        m_canvas->setSnapEnabled(snapAct->isChecked());
    } else if (chosen == gridSizeAct) {
        bool ok;
        const int sz = QInputDialog::getInt(
            m_canvas, QStringLiteral("Set Grid Size"),
            QStringLiteral("Grid spacing (px):"),
            m_canvas->gridSize(), 5, 200, 5, &ok);
        if (ok) m_canvas->setGridSize(sz);
    }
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

    QToolBar *tb = addToolBar(tr("Canvas"));
    tb->addAction(tr("Sync to Editor"), this, &GraphCanvas::writeBack);

    m_writeTimer = new QTimer(this);
    m_writeTimer->setSingleShot(true);
    connect(m_writeTimer, &QTimer::timeout, this, &GraphCanvas::writeBack);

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
    m_scene->setSceneRect(-10.0, -10.0, (bb.UR.x - bb.LL.x) + 20.0,
                                        (bb.UR.y - bb.LL.y) + 20.0);

    char shapeKey[] = "shape";
    char labelKey[] = "label";

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        if (!AGDATA(n)) continue;
        const pointf coord = ND_coord(n);
        const double w  = ND_width(n) * 72.0;
        const double h  = ND_height(n) * 72.0;
        const double sx = coord.x - bb.LL.x - w/2.0;
        const double sy = bb.UR.y - coord.y  - h/2.0;
        const QString nodeName = QString::fromUtf8(agnameof(n));
        char *lv = agget(n, labelKey);
        const QString label = (lv && lv[0] && std::strcmp(lv, "\\N") != 0)
            ? QString::fromUtf8(lv) : nodeName;
        char *sv = agget(n, shapeKey);
        const QString shape = (sv && sv[0])
            ? QString::fromUtf8(sv) : QStringLiteral("ellipse");
        NodeItem *item = new NodeItem(nodeName, label, w, h, shape, this);
        item->setPos(sx, sy);
        m_scene->addItem(item);
        m_nodeItems[nodeName] = item;
    }

    char eLabelKey[]      = "label";
    char eColorKey[]      = "color";
    char ePenwidthKey[]   = "penwidth";
    char eStyleKey[]      = "style";
    char eArrowheadKey[]  = "arrowhead";
    char eDirKey[]        = "dir";
    char eWeightKey[]     = "weight";
    char eConstraintKey[] = "constraint";

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) {
            const QString tName = QString::fromUtf8(agnameof(agtail(e)));
            const QString hName = QString::fromUtf8(agnameof(aghead(e)));
            NodeItem *tail = m_nodeItems.value(tName);
            NodeItem *head = m_nodeItems.value(hName);
            if (!tail || !head || tail == head) continue;

            EdgeItem *edge = new EdgeItem(tail, head, this);

            auto gs = [&](char *key, const QString &def) -> QString {
                char *v = agget(e, key);
                return (v && v[0]) ? QString::fromUtf8(v) : def;
            };
            auto gd = [&](char *key, double def) -> double {
                char *v = agget(e, key);
                if (!v || !v[0]) return def;
                bool ok; double d = QString::fromUtf8(v).toDouble(&ok);
                return ok ? d : def;
            };

            edge->setEdgeLabel   (gs(eLabelKey,     QStringLiteral("")));
            edge->setEdgeColor   (gs(eColorKey,     QStringLiteral("black")));
            edge->setEdgePenwidth(gd(ePenwidthKey,  1.0));
            edge->setEdgeStyle   (gs(eStyleKey,     QStringLiteral("solid")));
            edge->setArrowhead   (gs(eArrowheadKey, QStringLiteral("normal")));
            edge->setArrowdir    (gs(eDirKey,       QStringLiteral("forward")));
            edge->setEdgeWeight  (gd(eWeightKey,    1.0));
            {
                char *v = agget(e, eConstraintKey);
                edge->setConstraint(!v || !v[0] || std::strcmp(v, "false") != 0);
            }

            m_scene->addItem(edge);
            m_edgeItems.append(edge);
            tail->addEdge(edge);
            head->addEdge(edge);
        }
    }

    if (isVisible()) {
        QTimer::singleShot(0, this, [this]() {
            m_view->fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
            m_firstShow = false;
        });
    }
}

// ── write-back ────────────────────────────────────────────────────────────────

void GraphCanvas::scheduleWriteBack() { m_writeTimer->start(150); }

void GraphCanvas::flushWriteBack() { m_writeTimer->stop(); writeBack(); }

void GraphCanvas::writeBack() {
    if (!graphWindow) return;

    Agraph_t *g = nullptr;
    if (!m_originalDot.isEmpty()) {
        QByteArray bytes = m_originalDot.toUtf8();
        g = agmemread(bytes.constData());
    }
    if (!g) {
        std::string ns = m_graphName.toStdString();
        g = agopen(ns.data(), m_graphDesc, nullptr);
    }
    if (!g) return;

    // Node attribute defaults
    char posKey[]   = "pos";   char posDef[]   = "";
    char lblKey[]   = "label"; char lblDef[]   = "\\N";
    char shpKey[]   = "shape"; char shpDef[]   = "ellipse";
    agattr(g, AGNODE, posKey, posDef);
    agattr(g, AGNODE, lblKey, lblDef);
    agattr(g, AGNODE, shpKey, shpDef);

    // Edge attribute defaults
    char eLblKey[]  = "label";      char eLblDef[]  = "";
    char eClrKey[]  = "color";      char eClrDef[]  = "";
    char ePwKey[]   = "penwidth";   char ePwDef[]   = "";
    char eStKey[]   = "style";      char eStDef[]   = "";
    char eAhKey[]   = "arrowhead";  char eAhDef[]   = "";
    char eDirKey[]  = "dir";        char eDirDef[]  = "";
    char eWtKey[]   = "weight";     char eWtDef[]   = "";
    char eCnKey[]   = "constraint"; char eCnDef[]   = "";
    agattr(g, AGEDGE, eLblKey, eLblDef);
    agattr(g, AGEDGE, eClrKey, eClrDef);
    agattr(g, AGEDGE, ePwKey,  ePwDef);
    agattr(g, AGEDGE, eStKey,  eStDef);
    agattr(g, AGEDGE, eAhKey,  eAhDef);
    agattr(g, AGEDGE, eDirKey, eDirDef);
    agattr(g, AGEDGE, eWtKey,  eWtDef);
    agattr(g, AGEDGE, eCnKey,  eCnDef);

    // Remove stale nodes
    {
        QVector<Agnode_t *> rem;
        for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n))
            if (!m_nodeItems.contains(QString::fromUtf8(agnameof(n))))
                rem.append(n);
        for (Agnode_t *n : rem) agdelnode(g, n);
    }

    // Update/add nodes
    for (auto it = m_nodeItems.constBegin(); it != m_nodeItems.constEnd(); ++it) {
        const NodeItem *item = it.value();
        QByteArray nb = it.key().toUtf8();
        Agnode_t *n = agnode(g, nb.data(), 1);
        if (!n) continue;
        const QPointF c = item->mapToScene(item->boundingRect().center());
        const double gvX = c.x() + m_bbLLx, gvY = m_bbURy - c.y();
        QByteArray pb = QStringLiteral("%1,%2!").arg(gvX,0,'f',2).arg(gvY,0,'f',2).toLatin1();
        agset(n, posKey, pb.data());
        QByteArray lb = item->label().toUtf8();
        agset(n, lblKey, lb.data());
        QByteArray sb = item->nodeShape().toUtf8();
        agset(n, shpKey, sb.data());
    }

    // Remove all edges then re-add
    {
        QVector<Agedge_t *> rem;
        for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n))
            for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e))
                rem.append(e);
        for (Agedge_t *e : rem) agdeledge(g, e);
    }
    for (EdgeItem *edge : std::as_const(m_edgeItems)) {
        QByteArray tb2 = edge->tail()->name().toUtf8();
        QByteArray hb2 = edge->head()->name().toUtf8();
        Agnode_t *t = agnode(g, tb2.data(), 0);
        Agnode_t *h = agnode(g, hb2.data(), 0);
        if (!t || !h) continue;
        Agedge_t *ae = agedge(g, t, h, nullptr, 1);
        if (!ae) continue;
        if (!edge->edgeLabel().isEmpty()) {
            QByteArray v = edge->edgeLabel().toUtf8();
            agset(ae, eLblKey, v.data());
        }
        if (edge->edgeColor() != QLatin1String("black")) {
            QByteArray v = edge->edgeColor().toUtf8();
            agset(ae, eClrKey, v.data());
        }
        if (edge->edgePenwidth() != 1.0) {
            QByteArray v = QString::number(edge->edgePenwidth(),'f',2).toLatin1();
            agset(ae, ePwKey, v.data());
        }
        if (edge->edgeStyle() != QLatin1String("solid")) {
            QByteArray v = edge->edgeStyle().toUtf8();
            agset(ae, eStKey, v.data());
        }
        if (edge->arrowhead() != QLatin1String("normal")) {
            QByteArray v = edge->arrowhead().toUtf8();
            agset(ae, eAhKey, v.data());
        }
        if (edge->arrowdir() != QLatin1String("forward")) {
            QByteArray v = edge->arrowdir().toUtf8();
            agset(ae, eDirKey, v.data());
        }
        if (edge->edgeWeight() != 1.0) {
            QByteArray v = QString::number(edge->edgeWeight(),'f',2).toLatin1();
            agset(ae, eWtKey, v.data());
        }
        if (!edge->constraint()) {
            agset(ae, eCnKey, const_cast<char *>("false"));
        }
    }

    const QString result = graphToDotString(g);
    agclose(g);
    if (result.isEmpty()) return;
    m_originalDot = result;
    emit dotUpdated(result);
    if (QFileInfo(graphWindow->currentFile()).isAbsolute())
        graphWindow->save();
}

// ── grid snap ─────────────────────────────────────────────────────────────────

QPointF GraphCanvas::snapToGrid(const QPointF &pos) const {
    const qreal g = m_gridSize;
    return QPointF(std::round(pos.x()/g)*g, std::round(pos.y()/g)*g);
}

// ── structural operations ─────────────────────────────────────────────────────

void GraphCanvas::createNodeAt(const QPointF &scenePos) {
    QString name;
    do { name = QStringLiteral("node%1").arg(++m_nodeCounter); }
    while (m_nodeItems.contains(name));
    constexpr qreal w = 72.0, h = 36.0;
    NodeItem *item = new NodeItem(name, name, w, h, QStringLiteral("ellipse"), this);
    item->setPos(scenePos - QPointF(w/2.0, h/2.0));
    m_scene->addItem(item);
    m_nodeItems[name] = item;
    scheduleWriteBack();
}

void GraphCanvas::deleteNode(NodeItem *node) {
    if (!node) return;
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
    statusBar()->showMessage(tr("Click target node to connect — Escape to cancel"));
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

// ── property editing ──────────────────────────────────────────────────────────

void GraphCanvas::editNodeLabel(NodeItem *node) {
    bool ok;
    const QString v = QInputDialog::getText(
        this, tr("Edit Label"), tr("Label:"),
        QLineEdit::Normal, node->label(), &ok);
    if (ok) { node->setLabel(v); scheduleWriteBack(); }
}

void GraphCanvas::editNodeShape(NodeItem *node) {
    static const QStringList kShapes = {
        QStringLiteral("ellipse"),       QStringLiteral("circle"),
        QStringLiteral("doublecircle"),  QStringLiteral("box"),
        QStringLiteral("rectangle"),     QStringLiteral("square"),
        QStringLiteral("diamond"),       QStringLiteral("parallelogram"),
        QStringLiteral("hexagon"),       QStringLiteral("octagon"),
        QStringLiteral("doubleoctagon"), QStringLiteral("tripleoctagon"),
        QStringLiteral("triangle"),      QStringLiteral("invtriangle"),
        QStringLiteral("house"),         QStringLiteral("invhouse"),
        QStringLiteral("trapezium"),     QStringLiteral("invtrapezium"),
        QStringLiteral("Mdiamond"),      QStringLiteral("Msquare"),
        QStringLiteral("Mcircle"),       QStringLiteral("star"),
        QStringLiteral("cylinder"),      QStringLiteral("note"),
        QStringLiteral("tab"),           QStringLiteral("folder"),
        QStringLiteral("box3d"),         QStringLiteral("component"),
        QStringLiteral("polygon"),       QStringLiteral("plain"),
        QStringLiteral("underline"),     QStringLiteral("promoter"),
        QStringLiteral("cds"),           QStringLiteral("terminator"),
        QStringLiteral("utr"),           QStringLiteral("primersite"),
        QStringLiteral("restrictionsite"), QStringLiteral("fivepoverhang"),
        QStringLiteral("threepoverhang"), QStringLiteral("noverhang"),
        QStringLiteral("assembly"),      QStringLiteral("signature"),
        QStringLiteral("insulator"),     QStringLiteral("ribosite"),
        QStringLiteral("rnastab"),       QStringLiteral("proteasesite"),
        QStringLiteral("proteinstab"),   QStringLiteral("rpromoter"),
        QStringLiteral("rarrow"),        QStringLiteral("larrow"),
        QStringLiteral("lpromoter"),
    };
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edit Shape"));
    auto *form  = new QFormLayout(&dlg);
    auto *combo = new QComboBox;
    combo->addItems(kShapes);
    const int idx = kShapes.indexOf(node->nodeShape());
    if (idx >= 0) combo->setCurrentIndex(idx);
    form->addRow(tr("Shape:"), combo);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(btns);
    if (dlg.exec() != QDialog::Accepted) return;
    node->setNodeShape(combo->currentText());
    scheduleWriteBack();
}

void GraphCanvas::editNodePosition(NodeItem *node) {
    const QPointF c = node->mapToScene(node->boundingRect().center());
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edit Position"));
    auto *form  = new QFormLayout(&dlg);
    auto *xSpin = new QDoubleSpinBox; xSpin->setRange(-99999,99999); xSpin->setDecimals(1); xSpin->setValue(c.x());
    auto *ySpin = new QDoubleSpinBox; ySpin->setRange(-99999,99999); ySpin->setDecimals(1); ySpin->setValue(c.y());
    form->addRow(tr("X (scene px):"), xSpin);
    form->addRow(tr("Y (scene px):"), ySpin);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(btns);
    if (dlg.exec() != QDialog::Accepted) return;
    node->setPos(QPointF(xSpin->value(), ySpin->value()) - node->boundingRect().center());
    for (EdgeItem *e : std::as_const(node->edges())) e->updatePos();
    scheduleWriteBack();
}

void GraphCanvas::editEdgeProperties(EdgeItem *edge) {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edge Properties"));
    auto *form = new QFormLayout(&dlg);

    auto *labelEdit = new QLineEdit(edge->edgeLabel());
    auto *colorEdit = new QLineEdit(edge->edgeColor());

    auto *penwidthSpin = new QDoubleSpinBox;
    penwidthSpin->setRange(0.1, 20.0); penwidthSpin->setDecimals(1);
    penwidthSpin->setSingleStep(0.5);  penwidthSpin->setValue(edge->edgePenwidth());

    const QStringList styles = { QStringLiteral("solid"), QStringLiteral("dashed"),
                                  QStringLiteral("dotted"), QStringLiteral("bold") };
    auto *styleCombo = new QComboBox; styleCombo->addItems(styles);
    { int i = styles.indexOf(edge->edgeStyle()); if (i>=0) styleCombo->setCurrentIndex(i); }

    const QStringList arrowheads = {
        QStringLiteral("normal"), QStringLiteral("inv"),    QStringLiteral("dot"),
        QStringLiteral("odot"),   QStringLiteral("none"),   QStringLiteral("empty"),
        QStringLiteral("diamond"),QStringLiteral("box"),    QStringLiteral("vee"),
        QStringLiteral("curve"),  QStringLiteral("icurve"), QStringLiteral("tee"),
        QStringLiteral("crow"),   QStringLiteral("open"),
    };
    auto *arrowheadCombo = new QComboBox; arrowheadCombo->addItems(arrowheads);
    { int i = arrowheads.indexOf(edge->arrowhead()); if (i>=0) arrowheadCombo->setCurrentIndex(i); }

    const QStringList dirs = { QStringLiteral("forward"), QStringLiteral("back"),
                                QStringLiteral("both"),    QStringLiteral("none") };
    auto *dirCombo = new QComboBox; dirCombo->addItems(dirs);
    { int i = dirs.indexOf(edge->arrowdir()); if (i>=0) dirCombo->setCurrentIndex(i); }

    auto *weightSpin = new QDoubleSpinBox;
    weightSpin->setRange(0.0, 1000.0); weightSpin->setDecimals(1);
    weightSpin->setSingleStep(1.0);    weightSpin->setValue(edge->edgeWeight());

    auto *constraintCheck = new QCheckBox; constraintCheck->setChecked(edge->constraint());

    form->addRow(tr("Label:"),           labelEdit);
    form->addRow(tr("Color:"),           colorEdit);
    form->addRow(tr("Pen width:"),       penwidthSpin);
    form->addRow(tr("Style:"),           styleCombo);
    form->addRow(tr("Arrowhead:"),       arrowheadCombo);
    form->addRow(tr("Arrow direction:"), dirCombo);
    form->addRow(tr("Weight:"),          weightSpin);
    form->addRow(tr("Constraint:"),      constraintCheck);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(btns);

    if (dlg.exec() != QDialog::Accepted) return;
    edge->setEdgeLabel   (labelEdit->text());
    edge->setEdgeColor   (colorEdit->text().isEmpty()
                              ? QStringLiteral("black") : colorEdit->text());
    edge->setEdgePenwidth(penwidthSpin->value());
    edge->setEdgeStyle   (styleCombo->currentText());
    edge->setArrowhead   (arrowheadCombo->currentText());
    edge->setArrowdir    (dirCombo->currentText());
    edge->setEdgeWeight  (weightSpin->value());
    edge->setConstraint  (constraintCheck->isChecked());
    scheduleWriteBack();
}

void GraphCanvas::closeEvent(QCloseEvent *event) {
    event->accept();
    if (!graphWindow) return;
    if (subWindowRef)
        graphWindow->parentFrm->mdiArea->removeSubWindow(subWindowRef);
    MdiChild *gw = graphWindow;
    graphWindow  = nullptr;
    QTimer::singleShot(0, [gw]() { gw->canvasFrm = nullptr; });
}
