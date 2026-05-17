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

#include <QGraphicsItem>
#include <QGraphicsView>
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QVector>

#include <gvc/gvc.h>

class EdgeItem;
class GraphCanvas;
class MdiChild;
class QGraphicsScene;
class QMdiSubWindow;

// One graph node rendered as a draggable shape.
class NodeItem : public QGraphicsItem {
public:
    NodeItem(const QString &name, const QString &label,
             qreal width, qreal height, const QString &shape,
             GraphCanvas *canvas, QGraphicsItem *parent = nullptr);

    const QString &name()      const { return m_name;  }
    const QString &label()     const { return m_label; }
    const QString &nodeShape() const { return m_shape; }
    void setLabel(const QString &l) { m_label = l; update(); }

    void addEdge(EdgeItem *edge);
    void removeEdge(EdgeItem *edge);
    const QVector<EdgeItem *> &edges() const { return m_edges; }

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *,
               QWidget *) override;

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;

private:
    QString      m_name;
    QString      m_label;
    QString      m_shape;
    qreal        m_width;
    qreal        m_height;
    QVector<EdgeItem *> m_edges;
    GraphCanvas *m_canvas;
};

// Straight-line edge with arrowhead; updates position when nodes move.
class EdgeItem : public QGraphicsItem {
public:
    EdgeItem(NodeItem *tail, NodeItem *head,
             GraphCanvas *canvas, QGraphicsItem *parent = nullptr);
    void updatePos();

    NodeItem *tail() const { return m_tail; }
    NodeItem *head() const { return m_head; }

    QRectF       boundingRect() const override;
    QPainterPath shape()        const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *,
               QWidget *) override;

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;

private:
    NodeItem    *m_tail;
    NodeItem    *m_head;
    GraphCanvas *m_canvas;
    QLineF       m_line;
    static constexpr double kArrowSize = 10.0;
};

// Custom view that handles canvas-level mouse/keyboard events.
class CanvasView : public QGraphicsView {
    Q_OBJECT
public:
    explicit CanvasView(QGraphicsScene *scene, GraphCanvas *canvas,
                        QWidget *parent = nullptr);
protected:
    void mousePressEvent(QMouseEvent *event)        override;
    void mouseReleaseEvent(QMouseEvent *event)      override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event)            override;
private:
    GraphCanvas *m_canvas;
};

// Interactive canvas window.  Call loadGraph() after a successful gvLayout().
class GraphCanvas : public QMainWindow {
    Q_OBJECT
public:
    explicit GraphCanvas(QWidget *parent = nullptr);

    void loadGraph(Agraph_t *g);

    // Called by nodes/view to trigger deferred write-back.
    void scheduleWriteBack();
    // Immediately regenerate DOT from scene and emit dotUpdated.
    void writeBack();

    // Structural operations
    void createNodeAt(const QPointF &scenePos);
    void deleteNode(NodeItem *node);
    void startConnecting(NodeItem *from);
    void cancelConnecting();
    void completeEdge(NodeItem *to);
    void deleteEdge(EdgeItem *edge);
    void editNodeLabel(NodeItem *node);
    void editNodePosition(NodeItem *node);

    bool    snapEnabled() const { return m_snapEnabled; }
    int     gridSize()    const { return m_gridSize;    }
    QPointF snapToGrid(const QPointF &pos) const;

    MdiChild      *graphWindow = nullptr;
    QMdiSubWindow *subWindowRef = nullptr;

signals:
    void dotUpdated(const QString &dot);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent  *event)  override;

private:
    QGraphicsScene *m_scene;
    CanvasView     *m_view;
    QMap<QString, NodeItem *> m_nodeItems;
    QVector<EdgeItem *>       m_edgeItems;

    QString    m_originalDot;
    QString    m_graphName  = QStringLiteral("G");
    Agdesc_t   m_graphDesc  = Agdirected;
    double     m_bbLLx      = 0.0;
    double     m_bbURy      = 0.0;
    bool       m_snapEnabled = false;
    int        m_gridSize   = 20;
    bool       m_firstShow  = true;
    bool       m_writePending = false;
    int        m_nodeCounter  = 0;
    NodeItem  *m_connectingFrom = nullptr;

    friend class CanvasView;
};
