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
#include <QLabel>
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QTimer>
#include <QUndoStack>
#include <QVector>

#include <gvc/gvc.h>

class EdgeItem;
class EdgeLabelItem;
class GraphCanvas;
class MdiChild;
class QGraphicsScene;
class QMdiSubWindow;
class QUndoCommand;

// ── Snapshots (used by undo command classes) ──────────────────────────────────

struct NodeSnapshot {
    QString name, label, shape, fillcolor, bordercolor, fontcolor, fontname, nodeStyle;
    double  fontsize    = 14.0;
    int     peripheries = 1;
    QPointF pos;
    qreal   width  = 72.0;
    qreal   height = 36.0;
    QMap<QString, QString> dotAttrs;
};

struct EdgeSnapshot {
    QString tailName, headName, label, color, style, arrowhead, arrowdir;
    double  penwidth     = 1.0;
    double  weight       = 1.0;
    bool    constraint   = true;
    bool    hasLabelItem = false;
    QPointF labelPos;
};

// One graph node rendered as a draggable shape.
class NodeItem : public QGraphicsItem {
public:
    NodeItem(const QString &name, const QString &label,
             qreal width, qreal height, const QString &shape,
             GraphCanvas *canvas, QGraphicsItem *parent = nullptr);

    const QString &name()      const { return m_name;  }
    const QString &label()     const { return m_label; }
    const QString &nodeShape() const { return m_shape; }
    void setLabel    (const QString &l) { m_label = l; update(); }
    void setNodeShape(const QString &s) { m_shape = s; update(); }
    void setSize(qreal w, qreal h) { prepareGeometryChange(); m_width = w; m_height = h; update(); }

    // Visual DOT attributes
    QString fillcolor()   const { return m_fillcolor;   }
    QString bordercolor() const { return m_bordercolor; }
    QString fontcolor()   const { return m_fontcolor;   }
    QString fontname()    const { return m_fontname;    }
    double  fontsize()    const { return m_fontsize;    }
    QString nodeStyle()   const { return m_nodeStyle;   }
    int     peripheries() const { return m_peripheries; }

    void setFillcolor  (const QString &v) { m_fillcolor   = v; update(); }
    void setBordercolor(const QString &v) { m_bordercolor = v; update(); }
    void setFontcolor  (const QString &v) { m_fontcolor   = v; update(); }
    void setFontname   (const QString &v) { m_fontname    = v; update(); }
    void setFontsize   (double v)         { m_fontsize    = v; update(); }
    void setNodeStyle  (const QString &v) { m_nodeStyle   = v; update(); }
    void setPeripheries(int v)            { m_peripheries = v; update(); }

    // Passthrough DOT attrs (tooltip, URL, group, etc.)
    QString dotAttr(const QString &key) const { return m_dotAttrs.value(key); }
    void    setDotAttr(const QString &key, const QString &val) { m_dotAttrs[key] = val; }
    void    clearDotAttrs() { m_dotAttrs.clear(); }
    const QMap<QString, QString> &dotAttrs() const { return m_dotAttrs; }

    void addEdge   (EdgeItem *edge);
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
    QString m_name;
    QString m_label;
    QString m_shape;
    qreal   m_width;
    qreal   m_height;

    QString m_fillcolor   = QStringLiteral("white");
    QString m_bordercolor = QStringLiteral("black");
    QString m_fontcolor   = QStringLiteral("black");
    QString m_fontname;
    double  m_fontsize    = 14.0;
    QString m_nodeStyle;
    int     m_peripheries = 1;

    QMap<QString, QString> m_dotAttrs;
    QVector<EdgeItem *>    m_edges;
    GraphCanvas           *m_canvas;
};

// Draggable edge label (lp attribute).
class EdgeLabelItem : public QGraphicsItem {
public:
    EdgeLabelItem(const QString &text, EdgeItem *edge, GraphCanvas *canvas,
                  QGraphicsItem *parent = nullptr);

    const QString &text() const { return m_text; }
    void setText(const QString &t) { m_text = t; update(); }
    void syncToMidpoint();
    void detach() { m_edge = nullptr; }

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *,
               QWidget *) override;

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;

private:
    QString      m_text;
    EdgeItem    *m_edge;
    GraphCanvas *m_canvas;
};

// Edge with full DOT property support.
class EdgeItem : public QGraphicsItem {
public:
    EdgeItem(NodeItem *tail, NodeItem *head,
             GraphCanvas *canvas, QGraphicsItem *parent = nullptr);
    void updatePos();

    NodeItem *tail() const { return m_tail; }
    NodeItem *head() const { return m_head; }

    EdgeLabelItem *labelItem() const        { return m_labelItem; }
    void setLabelItem(EdgeLabelItem *item)  { m_labelItem = item; }

    QString edgeLabel()    const { return m_label;      }
    QString edgeColor()    const { return m_color;      }
    double  edgePenwidth() const { return m_penwidth;   }
    QString edgeStyle()    const { return m_style;      }
    QString arrowhead()    const { return m_arrowhead;  }
    QString arrowdir()     const { return m_arrowdir;   }
    double  edgeWeight()   const { return m_weight;     }
    bool    constraint()   const { return m_constraint; }

    void setEdgeLabel   (const QString &v) { m_label     = v; if (m_labelItem) m_labelItem->setText(v); update(); }
    void setEdgeColor   (const QString &v) { m_color     = v; update(); }
    void setEdgePenwidth(double v)         { m_penwidth  = v; update(); }
    void setEdgeStyle   (const QString &v) { m_style     = v; update(); }
    void setArrowhead   (const QString &v) { m_arrowhead = v; update(); }
    void setArrowdir    (const QString &v) { m_arrowdir  = v; update(); }
    void setEdgeWeight  (double v)         { m_weight    = v; }
    void setConstraint  (bool v)           { m_constraint = v; }

    QRectF       boundingRect() const override;
    QPainterPath shape()        const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *,
               QWidget *) override;

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    void drawArrowTip(QPainter *painter, const QPointF &tip,
                      double angle, const QString &style,
                      const QColor &col) const;

    NodeItem      *m_tail;
    NodeItem      *m_head;
    GraphCanvas   *m_canvas;
    EdgeLabelItem *m_labelItem = nullptr;
    QLineF         m_line;

    QString m_label;
    QString m_color      = QStringLiteral("black");
    double  m_penwidth   = 1.0;
    QString m_style      = QStringLiteral("solid");
    QString m_arrowhead  = QStringLiteral("normal");
    QString m_arrowdir   = QStringLiteral("forward");
    double  m_weight     = 1.0;
    bool    m_constraint = true;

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
    GraphCanvas            *m_canvas;
    QMap<QString, QPointF>  m_preDragPositions;
};

// Interactive canvas window.
class GraphCanvas : public QMainWindow {
    Q_OBJECT
public:
    explicit GraphCanvas(QWidget *parent = nullptr);

    void loadGraph(Agraph_t *g, bool clearUndoHistory = true);

    void scheduleWriteBack();
    void writeBack();
    void flushWriteBack();
    void setLayoutIndicator(const QString &name);

    void createNodeAt(const QPointF &scenePos);
    void deleteNode(NodeItem *node);
    void startConnecting(NodeItem *from);
    void cancelConnecting();
    void completeEdge(NodeItem *to);
    void deleteEdge(EdgeItem *edge);

    void editNodeLabel     (NodeItem *node);
    void editNodeShape     (NodeItem *node);
    void editNodePosition  (NodeItem *node);
    void editNodeProperties(NodeItem *node);
    void editEdgeProperties(EdgeItem *edge);
    void editEdgeLabel     (EdgeItem *edge);

    bool    snapEnabled() const { return m_snapEnabled; }
    int     gridSize()    const { return m_gridSize;    }
    void    setSnapEnabled(bool on) { m_snapEnabled = on; }
    void    setGridSize(int px)     { m_gridSize = px; }
    QPointF snapToGrid(const QPointF &pos) const;

    // Undo support
    NodeItem *nodeItem(const QString &name) const { return m_nodeItems.value(name); }
    EdgeItem *edgeItemBetween(const QString &tailName, const QString &headName) const;
    void applyNodeState(const NodeSnapshot &s);
    void applyEdgeState(const EdgeSnapshot &s);
    void pushUndoCommand(QUndoCommand *cmd);

    bool m_userHasMoved  = false;
    bool m_userMovedNode = false;
    bool m_loading       = false;

    MdiChild      *graphWindow   = nullptr;
    QMdiSubWindow *subWindowRef  = nullptr;

    QUndoStack    *m_undoStack   = nullptr;

signals:
    void dotUpdated(const QString &dot);
    void requestManualLayout();

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent  *event)  override;

private:
    // Low-level scene operations (used by undo commands)
    NodeItem *_addNodeFromSnapshot(const NodeSnapshot &s);
    void      _removeNodeItem(const QString &name);
    EdgeItem *_addEdgeFromSnapshot(const EdgeSnapshot &s);
    void      _removeEdgeItem(EdgeItem *edge);

    QGraphicsScene *m_scene;
    CanvasView     *m_view;
    QMap<QString, NodeItem *> m_nodeItems;
    QVector<EdgeItem *>       m_edgeItems;
    QTimer         *m_writeTimer;

    QString    m_originalDot;
    QString    m_graphName = QStringLiteral("G");
    Agdesc_t   m_graphDesc = Agdirected;
    double     m_bbLLx      = 0.0;
    double     m_bbURy      = 0.0;
    bool       m_snapEnabled = false;
    int        m_gridSize   = 20;
    bool       m_firstShow  = true;
    int        m_nodeCounter  = 0;
    NodeItem  *m_connectingFrom = nullptr;
    QLabel    *m_layoutLabel    = nullptr;

    friend class CanvasView;
    friend class MoveNodeCommand;
    friend class NodePropertyCommand;
    friend class EdgePropertyCommand;
    friend class CreateNodeCommand;
    friend class DeleteNodeCommand;
    friend class CreateEdgeCommand;
    friend class DeleteEdgeCommand;
};
