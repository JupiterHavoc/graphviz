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
#include <QGraphicsLineItem>
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QVector>

#include <gvc/gvc.h>

class EdgeItem;
class MdiChild;
class QGraphicsScene;
class QGraphicsView;
class QMdiSubWindow;

// One graph node rendered as a draggable rounded rectangle.
class NodeItem : public QGraphicsItem {
public:
    NodeItem(const QString &name, const QString &label,
             qreal width, qreal height, QGraphicsItem *parent = nullptr);

    const QString &name() const { return m_name; }
    void addEdge(EdgeItem *edge);

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
               QWidget *widget) override;

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    QString m_name;
    QString m_label;
    qreal m_width;
    qreal m_height;
    QVector<EdgeItem *> m_edges;
};

// Straight-line edge with arrowhead between two NodeItems; updates when nodes move.
class EdgeItem : public QGraphicsItem {
public:
    EdgeItem(NodeItem *tail, NodeItem *head, QGraphicsItem *parent = nullptr);
    void updatePos();

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
               QWidget *widget) override;

private:
    NodeItem *m_tail;
    NodeItem *m_head;
    QLineF m_line;
    static constexpr double kArrowSize = 10.0;
};

// Interactive canvas window.  Call loadGraph() after a successful gvLayout().
class GraphCanvas : public QMainWindow {
    Q_OBJECT
public:
    explicit GraphCanvas(QWidget *parent = nullptr);

    // Reads node positions from the laid-out graph and populates the scene.
    void loadGraph(Agraph_t *g);

    MdiChild *graphWindow = nullptr;
    QMdiSubWindow *subWindowRef = nullptr;

signals:
    // Emitted by "Sync to Editor": carries updated DOT text with pos="x,y!" on each node.
    void dotUpdated(const QString &dot);

private slots:
    void syncToEditor();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QGraphicsScene *m_scene;
    QGraphicsView *m_view;
    QMap<QString, NodeItem *> m_nodeItems;
    QString m_originalDot; // DOT snapshot captured at load time, used for write-back
    double m_bbLLx = 0.0; // Graphviz bounding-box lower-left x (points)
    double m_bbURy = 0.0; // Graphviz bounding-box upper-right y (points)
};
