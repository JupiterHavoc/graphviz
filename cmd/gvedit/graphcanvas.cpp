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

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMdiSubWindow>
#include <QPainter>
#include <QPainterPath>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolBar>
#include <QDebug>
#include <QUndoCommand>
#include <QUndoStack>
#include <QVBoxLayout>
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
    const double rx = r.width() / 2.0, ry = r.height() / 2.0;
    for (int i = 0; i < n; ++i) {
        const double a = startAngle + 2.0 * M_PI * i / n;
        poly << QPointF(cx + rx * std::cos(a), cy - ry * std::sin(a));
    }
    return poly;
}

static QColor parseColor(const QString &name) {
    if (name.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0) return Qt::transparent;
    QColor c(name);
    return c.isValid() ? c : QColor();
}

// ── Custom color picker ───────────────────────────────────────────────────────

class GradientBox : public QWidget {
    Q_OBJECT
    int    m_hue = 0, m_sat = 200, m_val = 255;
    QImage m_img;

    void rebuild() {
        if (size().isEmpty()) return;
        m_img = QImage(size(), QImage::Format_RGB32);
        QPainter p(&m_img);
        QLinearGradient hg(0, 0, m_img.width(), 0);
        hg.setColorAt(0.0, Qt::white);
        hg.setColorAt(1.0, QColor::fromHsv(m_hue, 255, 255));
        p.fillRect(m_img.rect(), hg);
        QLinearGradient vg(0, 0, 0, m_img.height());
        vg.setColorAt(0.0, Qt::transparent);
        vg.setColorAt(1.0, Qt::black);
        p.fillRect(m_img.rect(), vg);
    }

    void pick(const QPointF &pt) {
        const int s = std::clamp(int(pt.x() * 255.0 / width()),  0, 255);
        const int v = std::clamp(255 - int(pt.y() * 255.0 / height()), 0, 255);
        m_sat = s; m_val = v;
        update();
        emit svChanged(s, v);
    }

public:
    explicit GradientBox(QWidget *parent = nullptr) : QWidget(parent) { setFixedSize(210, 210); }
    void setHue(int h) { m_hue = h; rebuild(); update(); }
    void setSV (int s, int v) { m_sat = s; m_val = v; update(); }

signals:
    void svChanged(int s, int v);

protected:
    void resizeEvent(QResizeEvent *) override { rebuild(); }
    void paintEvent(QPaintEvent *)  override {
        if (m_img.isNull()) rebuild();
        QPainter p(this);
        p.drawImage(0, 0, m_img);
        const qreal cx = qreal(m_sat) * width()  / 255.0;
        const qreal cy = qreal(255 - m_val) * height() / 255.0;
        p.setPen(QPen(Qt::black, 1));
        p.drawEllipse(QPointF(cx, cy), 6, 6);
        p.setPen(QPen(Qt::white, 1));
        p.drawEllipse(QPointF(cx, cy), 5, 5);
    }
    void mousePressEvent(QMouseEvent *e) override { pick(e->position()); }
    void mouseMoveEvent (QMouseEvent *e) override { if (e->buttons()) pick(e->position()); }
};

class HueBar : public QWidget {
    Q_OBJECT
    int    m_hue = 0;
    QImage m_img;

    void rebuild() {
        if (size().isEmpty()) return;
        m_img = QImage(width(), height(), QImage::Format_RGB32);
        const int h = m_img.height(), w = m_img.width();
        for (int y = 0; y < h; ++y) {
            const QRgb c = QColor::fromHsv(y * 359 / std::max(h - 1, 1), 255, 255).rgb();
            for (int x = 0; x < w; ++x)
                m_img.setPixel(x, y, c);
        }
    }

    void pick(const QPointF &pt) {
        m_hue = std::clamp(int(pt.y() * 359.0 / height()), 0, 359);
        update();
        emit hueChanged(m_hue);
    }

public:
    explicit HueBar(QWidget *parent = nullptr) : QWidget(parent) { setFixedSize(22, 210); }
    int  hue()     const { return m_hue; }
    void setHue(int h)   { m_hue = h; update(); }

signals:
    void hueChanged(int h);

protected:
    void resizeEvent(QResizeEvent *) override { rebuild(); }
    void paintEvent(QPaintEvent *)  override {
        if (m_img.isNull()) rebuild();
        QPainter p(this);
        p.drawImage(0, 0, m_img);
        const int y = int(qreal(m_hue) * height() / 359.0);
        p.setPen(QPen(Qt::white, 2));
        p.drawLine(0, y, width(), y);
    }
    void mousePressEvent(QMouseEvent *e) override { pick(e->position()); }
    void mouseMoveEvent (QMouseEvent *e) override { if (e->buttons()) pick(e->position()); }
};

class ColorPickerDialog : public QDialog {
    Q_OBJECT
    GradientBox *m_box;
    HueBar      *m_hueBar;
    QLabel      *m_preview;
    QLineEdit   *m_hexEdit;
    QSpinBox    *m_hSpin, *m_sSpin, *m_vSpin;
    QSpinBox    *m_rSpin, *m_gSpin, *m_bSpin;
    QColor       m_color;
    bool         m_updating = false;

    void applyColor(const QColor &c) {
        if (m_updating || !c.isValid()) return;
        m_updating = true;
        m_color = c;
        const int h = c.hsvHue() < 0 ? 0 : c.hsvHue();
        m_box->setHue(h);
        m_box->setSV(c.hsvSaturation(), c.value());
        m_hueBar->setHue(h);
        m_preview->setStyleSheet(
            QStringLiteral("background:%1;border:1px solid #888").arg(c.name()));
        m_hexEdit->setText(c.name());
        m_hSpin->setValue(h);
        m_sSpin->setValue(c.hsvSaturation());
        m_vSpin->setValue(c.value());
        m_rSpin->setValue(c.red());
        m_gSpin->setValue(c.green());
        m_bSpin->setValue(c.blue());
        m_updating = false;
    }

public:
    explicit ColorPickerDialog(const QColor &initial, QWidget *parent = nullptr)
        : QDialog(parent), m_color(initial.isValid() ? initial : Qt::white)
    {
        setWindowTitle(tr("Choose Color"));

        m_box     = new GradientBox(this);
        m_hueBar  = new HueBar(this);
        m_preview = new QLabel(this);
        m_preview->setFixedSize(60, 24);
        m_hexEdit = new QLineEdit(this);
        m_hexEdit->setFixedWidth(90);
        m_hexEdit->setPlaceholderText(QStringLiteral("#rrggbb"));

        auto mkSpin = [this](int lo, int hi) {
            auto *s = new QSpinBox(this);
            s->setRange(lo, hi);
            s->setFixedWidth(55);
            return s;
        };
        m_hSpin = mkSpin(0, 359);
        m_sSpin = mkSpin(0, 255);
        m_vSpin = mkSpin(0, 255);
        m_rSpin = mkSpin(0, 255);
        m_gSpin = mkSpin(0, 255);
        m_bSpin = mkSpin(0, 255);

        auto *buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        auto *pickerRow = new QHBoxLayout;
        pickerRow->setSpacing(6);
        pickerRow->addWidget(m_box);
        pickerRow->addWidget(m_hueBar);

        auto *previewRow = new QHBoxLayout;
        previewRow->addWidget(m_preview);
        previewRow->addWidget(new QLabel(QStringLiteral("Hex:"), this));
        previewRow->addWidget(m_hexEdit);
        previewRow->addStretch();

        auto *hsvRow = new QHBoxLayout;
        hsvRow->addWidget(new QLabel(QStringLiteral("H:"), this)); hsvRow->addWidget(m_hSpin);
        hsvRow->addWidget(new QLabel(QStringLiteral("S:"), this)); hsvRow->addWidget(m_sSpin);
        hsvRow->addWidget(new QLabel(QStringLiteral("V:"), this)); hsvRow->addWidget(m_vSpin);
        hsvRow->addStretch();

        auto *rgbRow = new QHBoxLayout;
        rgbRow->addWidget(new QLabel(QStringLiteral("R:"), this)); rgbRow->addWidget(m_rSpin);
        rgbRow->addWidget(new QLabel(QStringLiteral("G:"), this)); rgbRow->addWidget(m_gSpin);
        rgbRow->addWidget(new QLabel(QStringLiteral("B:"), this)); rgbRow->addWidget(m_bSpin);
        rgbRow->addStretch();

        auto *vlay = new QVBoxLayout(this);
        vlay->addLayout(pickerRow);
        vlay->addLayout(previewRow);
        vlay->addLayout(hsvRow);
        vlay->addLayout(rgbRow);
        vlay->addWidget(buttons);

        connect(m_box, &GradientBox::svChanged, this, [this](int s, int v) {
            applyColor(QColor::fromHsv(m_hueBar->hue(), s, v));
        });
        connect(m_hueBar, &HueBar::hueChanged, this, [this](int h) {
            applyColor(QColor::fromHsv(h, m_sSpin->value(), m_vSpin->value()));
        });
        connect(m_hexEdit, &QLineEdit::textEdited, this, [this](const QString &t) {
            QString s = t.trimmed();
            if (!s.startsWith(QLatin1Char('#'))) s.prepend(QLatin1Char('#'));
            applyColor(QColor(s));
        });
        auto onHSV = [this](int) {
            if (!m_updating)
                applyColor(QColor::fromHsv(m_hSpin->value(), m_sSpin->value(), m_vSpin->value()));
        };
        auto onRGB = [this](int) {
            if (!m_updating)
                applyColor(QColor(m_rSpin->value(), m_gSpin->value(), m_bSpin->value()));
        };
        connect(m_hSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onHSV);
        connect(m_sSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onHSV);
        connect(m_vSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onHSV);
        connect(m_rSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onRGB);
        connect(m_gSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onRGB);
        connect(m_bSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, onRGB);

        applyColor(m_color);
    }

    QColor selectedColor() const { return m_color; }
};

// Color picker widget: a colored label + "…" button, returns current color name.
static QWidget *makeColorWidget(const QString &initial, QWidget *parent,
                                 std::function<void(const QString &)> onChange) {
    auto *w    = new QWidget(parent);
    auto *hl   = new QHBoxLayout(w);
    hl->setContentsMargins(0,0,0,0);
    auto *swatch = new QLabel(w);
    swatch->setFixedSize(24, 20);
    swatch->setFrameShape(QFrame::Box);
    auto *edit   = new QLineEdit(initial, w);
    auto *btn    = new QPushButton(QStringLiteral("…"), w);
    btn->setFixedWidth(28);
    hl->addWidget(swatch);
    hl->addWidget(edit);
    hl->addWidget(btn);

    auto refresh = [swatch, edit]() {
        QColor c(edit->text());
        if (c.isValid())
            swatch->setStyleSheet(QStringLiteral("background:%1").arg(c.name()));
        else
            swatch->setStyleSheet(QString());
    };
    refresh();

    QObject::connect(edit, &QLineEdit::textChanged, w, [refresh, onChange, edit](const QString &) {
        refresh();
        onChange(edit->text());
    });
    QObject::connect(btn, &QPushButton::clicked, w, [edit, onChange, w]() {
        ColorPickerDialog dlg(QColor(edit->text()), w);
        if (dlg.exec() == QDialog::Accepted) {
            const QColor c = dlg.selectedColor();
            if (c.isValid()) {
                edit->setText(c.name());
                onChange(c.name());
            }
        }
    });
    return w;
}

// ── Snapshot helpers ──────────────────────────────────────────────────────────

static NodeSnapshot snapshotNode(const NodeItem *item) {
    return { item->name(), item->label(), item->nodeShape(),
             item->fillcolor(), item->bordercolor(), item->fontcolor(),
             item->fontname(), item->nodeStyle(), item->fontsize(),
             item->peripheries(), item->pos(),
             item->boundingRect().width(), item->boundingRect().height(),
             item->dotAttrs() };
}

static EdgeSnapshot snapshotEdge(const EdgeItem *e) {
    return { e->tail()->name(), e->head()->name(),
             e->edgeLabel(), e->edgeColor(), e->edgeStyle(),
             e->arrowhead(), e->arrowdir(),
             e->edgePenwidth(), e->edgeWeight(), e->constraint(),
             e->labelItem() != nullptr,
             e->labelItem() ? e->labelItem()->pos() : QPointF{} };
}

// ── Undo command classes ──────────────────────────────────────────────────────

class MoveNodeCommand : public QUndoCommand {
    GraphCanvas            *m_canvas;
    QMap<QString, QPointF>  m_before, m_after;
    bool                    m_firstRedo = true;
public:
    MoveNodeCommand(GraphCanvas *c, const QMap<QString,QPointF> &before,
                    const QMap<QString,QPointF> &after)
        : QUndoCommand(GraphCanvas::tr("Move Node")),
          m_canvas(c), m_before(before), m_after(after) {}

    void apply(const QMap<QString, QPointF> &positions) {
        for (auto it = positions.constBegin(); it != positions.constEnd(); ++it) {
            NodeItem *ni = m_canvas->nodeItem(it.key());
            if (!ni) continue;
            ni->setPos(it.value());
            for (EdgeItem *e : ni->edges()) {
                e->updatePos();
                if (e->labelItem()) e->labelItem()->syncToMidpoint();
            }
        }
        m_canvas->scheduleWriteBack();
    }
    void undo() override { apply(m_before); }
    void redo() override {
        if (m_firstRedo) { m_firstRedo = false; m_canvas->scheduleWriteBack(); return; }
        apply(m_after);
    }
};

class NodePropertyCommand : public QUndoCommand {
    GraphCanvas  *m_canvas;
    NodeSnapshot  m_before, m_after;
public:
    NodePropertyCommand(GraphCanvas *c, const NodeSnapshot &before,
                        const NodeSnapshot &after,
                        const QString &text = GraphCanvas::tr("Edit Node Properties"))
        : QUndoCommand(text), m_canvas(c), m_before(before), m_after(after) {}
    void undo() override { m_canvas->applyNodeState(m_before); }
    void redo() override { m_canvas->applyNodeState(m_after);  }
};

class EdgePropertyCommand : public QUndoCommand {
    GraphCanvas  *m_canvas;
    EdgeSnapshot  m_before, m_after;
public:
    EdgePropertyCommand(GraphCanvas *c, const EdgeSnapshot &before,
                        const EdgeSnapshot &after,
                        const QString &text = GraphCanvas::tr("Edit Edge Properties"))
        : QUndoCommand(text), m_canvas(c), m_before(before), m_after(after) {}
    void undo() override { m_canvas->applyEdgeState(m_before); }
    void redo() override { m_canvas->applyEdgeState(m_after);  }
};

class CreateNodeCommand : public QUndoCommand {
    GraphCanvas  *m_canvas;
    NodeSnapshot  m_snap;
public:
    CreateNodeCommand(GraphCanvas *c, const NodeSnapshot &snap)
        : QUndoCommand(GraphCanvas::tr("Create Node")), m_canvas(c), m_snap(snap) {}
    void undo() override { m_canvas->_removeNodeItem(m_snap.name); m_canvas->scheduleWriteBack(); }
    void redo() override { m_canvas->_addNodeFromSnapshot(m_snap);  m_canvas->scheduleWriteBack(); }
};

class DeleteNodeCommand : public QUndoCommand {
    GraphCanvas        *m_canvas;
    NodeSnapshot        m_nodeSnap;
    QVector<EdgeSnapshot> m_edgeSnaps;
public:
    DeleteNodeCommand(GraphCanvas *c, NodeItem *node)
        : QUndoCommand(GraphCanvas::tr("Delete Node")), m_canvas(c),
          m_nodeSnap(snapshotNode(node)) {
        for (EdgeItem *e : node->edges())
            m_edgeSnaps << snapshotEdge(e);
    }
    void undo() override {
        m_canvas->_addNodeFromSnapshot(m_nodeSnap);
        for (const EdgeSnapshot &es : std::as_const(m_edgeSnaps))
            m_canvas->_addEdgeFromSnapshot(es);
        m_canvas->scheduleWriteBack();
    }
    void redo() override { m_canvas->_removeNodeItem(m_nodeSnap.name); m_canvas->scheduleWriteBack(); }
};

class CreateEdgeCommand : public QUndoCommand {
    GraphCanvas  *m_canvas;
    EdgeSnapshot  m_snap;
public:
    CreateEdgeCommand(GraphCanvas *c, const EdgeSnapshot &snap)
        : QUndoCommand(GraphCanvas::tr("Create Edge")), m_canvas(c), m_snap(snap) {}
    void undo() override {
        EdgeItem *e = m_canvas->edgeItemBetween(m_snap.tailName, m_snap.headName);
        if (e) m_canvas->_removeEdgeItem(e);
        m_canvas->scheduleWriteBack();
    }
    void redo() override { m_canvas->_addEdgeFromSnapshot(m_snap); m_canvas->scheduleWriteBack(); }
};

class DeleteEdgeCommand : public QUndoCommand {
    GraphCanvas  *m_canvas;
    EdgeSnapshot  m_snap;
public:
    DeleteEdgeCommand(GraphCanvas *c, EdgeItem *edge)
        : QUndoCommand(GraphCanvas::tr("Delete Edge")), m_canvas(c),
          m_snap(snapshotEdge(edge)) {}
    void undo() override { m_canvas->_addEdgeFromSnapshot(m_snap);                              m_canvas->scheduleWriteBack(); }
    void redo() override {
        EdgeItem *e = m_canvas->edgeItemBetween(m_snap.tailName, m_snap.headName);
        if (e) m_canvas->_removeEdgeItem(e);
        m_canvas->scheduleWriteBack();
    }
};

// ── Record/Mrecord label parsing ──────────────────────────────────────────────
// Handles nested {} groups that flip horizontal/vertical orientation.

struct RecordCell {
    bool             isLeaf;
    QString          text;       // populated when isLeaf
    bool             horizontal; // split direction when !isLeaf
    QVector<RecordCell> cells;
};

// Forward declaration
static RecordCell parseRecordContent(const QString &s, bool horizontal);

static RecordCell parseRecordField(const QString &raw, bool horizontal) {
    QString p = raw.trimmed();
    if (p.startsWith(u'{') && p.endsWith(u'}'))
        return parseRecordContent(p.mid(1, p.length()-2).trimmed(), !horizontal);
    // Leaf: strip port syntax <port>
    if (p.startsWith(u'<')) {
        int gt = p.indexOf(u'>');
        if (gt >= 0) p = p.mid(gt+1).trimmed();
    }
    return RecordCell{true, p, horizontal, {}};
}

static RecordCell parseRecordContent(const QString &s, bool horizontal) {
    QStringList parts;
    int depth = 0, start = 0;
    for (int i = 0; i < s.length(); ++i) {
        if (s[i] == u'{') ++depth;
        else if (s[i] == u'}') --depth;
        else if (s[i] == u'|' && depth == 0) {
            parts << s.mid(start, i-start).trimmed();
            start = i+1;
        }
    }
    parts << s.mid(start).trimmed();

    if (parts.size() == 1)
        return parseRecordField(parts[0], horizontal);

    RecordCell result{false, {}, horizontal, {}};
    for (const QString &part : std::as_const(parts))
        result.cells << parseRecordField(part.trimmed(), horizontal);
    return result;
}

static void drawRecordCells(QPainter *painter, const RecordCell &cell, const QRectF &r,
                              const QFont &font, const QColor &textColor,
                              const QPen &borderPen) {
    if (cell.isLeaf) {
        painter->setFont(font);
        painter->setPen(textColor);
        painter->drawText(r, Qt::AlignCenter | Qt::TextWordWrap, cell.text);
        return;
    }
    const int n = cell.cells.size();
    if (n == 0) return;
    for (int i = 0; i < n; ++i) {
        QRectF cr;
        if (cell.horizontal) {
            const qreal fw = r.width() / n;
            cr = QRectF(r.left() + i*fw, r.top(), fw, r.height());
            if (i > 0) {
                painter->setPen(borderPen);
                painter->drawLine(QPointF(r.left()+i*fw, r.top()),
                                  QPointF(r.left()+i*fw, r.bottom()));
            }
        } else {
            const qreal fh = r.height() / n;
            cr = QRectF(r.left(), r.top() + i*fh, r.width(), fh);
            if (i > 0) {
                painter->setPen(borderPen);
                painter->drawLine(QPointF(r.left(),  r.top()+i*fh),
                                  QPointF(r.right(), r.top()+i*fh));
            }
        }
        drawRecordCells(painter, cell.cells[i], cr, font, textColor, borderPen);
    }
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

    // Style flags
    const QStringList styleFlags = m_nodeStyle.split(QRegularExpression(QStringLiteral("[,\\s]+")),
                                                      Qt::SkipEmptyParts);
    const bool hasDashed    = styleFlags.contains(QStringLiteral("dashed"),    Qt::CaseInsensitive);
    const bool hasDotted    = styleFlags.contains(QStringLiteral("dotted"),    Qt::CaseInsensitive);
    const bool hasBold      = styleFlags.contains(QStringLiteral("bold"),      Qt::CaseInsensitive);
    const bool hasRounded   = styleFlags.contains(QStringLiteral("rounded"),   Qt::CaseInsensitive);
    const bool hasDiagonals = styleFlags.contains(QStringLiteral("diagonals"), Qt::CaseInsensitive);

    // Fill — always show fillcolor on canvas for immediate feedback
    QColor fill = parseColor(m_fillcolor);
    if (!fill.isValid()) fill = QColor(Qt::white);
    if (isSelected()) fill = fill.lighter(140);
    painter->setBrush(fill);

    // Border
    QColor border = parseColor(m_bordercolor);
    if (!border.isValid()) border = Qt::black;
    QPen pen(border, hasBold ? 3.0 : 1.5);
    if (hasDashed)      pen.setStyle(Qt::DashLine);
    else if (hasDotted) pen.setStyle(Qt::DotLine);
    painter->setPen(pen);

    const QRectF  r = boundingRect();
    const QString s = nodeShape().toLower();

    // Record/Mrecord: subdivided label layout — handle entirely and return early
    if (s == QLatin1String("record") || s == QLatin1String("mrecord")) {
        const bool rounded = (s == QLatin1String("mrecord"));
        if (rounded) painter->drawRoundedRect(r, 6, 6);
        else         painter->drawRect(r);

        QFont font;
        if (!m_fontname.isEmpty()) font.setFamily(m_fontname);
        font.setPointSizeF(m_fontsize > 0 ? m_fontsize : 14.0);
        QColor fc = parseColor(m_fontcolor);
        if (!fc.isValid()) fc = Qt::black;

        QString raw = m_label.trimmed();
        if (raw.startsWith(u'{') && raw.endsWith(u'}'))
            raw = raw.mid(1, raw.length()-2).trimmed();
        const RecordCell root = parseRecordContent(raw, true);
        drawRecordCells(painter, root, r, font, fc, pen);
        return;
    }

    // Draw shape (same set as before, plus rounded variant)
    auto drawShape = [&](const QRectF &rc) {
        const qreal cx2 = rc.center().x(), cy2 = rc.center().y();
        const qreal w2  = rc.width(),      h2  = rc.height();
        if (s == QLatin1String("box") || s == QLatin1String("rect") ||
            s == QLatin1String("rectangle") || s == QLatin1String("square")) {
            if (hasRounded) painter->drawRoundedRect(rc, 8, 8);
            else            painter->drawRect(rc);
        } else if (s == QLatin1String("circle")) {
            const qreal d = std::min(w2, h2);
            painter->drawEllipse(QRectF(cx2-d/2, cy2-d/2, d, d));
        } else if (s == QLatin1String("doublecircle")) {
            painter->drawEllipse(rc);
            painter->drawEllipse(rc.adjusted(4,4,-4,-4));
        } else if (s == QLatin1String("diamond") || s == QLatin1String("mdiamond")) {
            QPolygonF p;
            p << QPointF(cx2, rc.top()) << QPointF(rc.right(), cy2)
              << QPointF(cx2, rc.bottom()) << QPointF(rc.left(), cy2);
            painter->drawPolygon(p);
        } else if (s == QLatin1String("parallelogram")) {
            const qreal sk = w2*0.2;
            QPolygonF p;
            p << QPointF(rc.left()+sk, rc.top()) << QPointF(rc.right(), rc.top())
              << QPointF(rc.right()-sk, rc.bottom()) << QPointF(rc.left(), rc.bottom());
            painter->drawPolygon(p);
        } else if (s == QLatin1String("hexagon")) {
            painter->drawPolygon(regularPolygon(6, rc));
        } else if (s == QLatin1String("octagon") || s == QLatin1String("msquare")) {
            painter->drawPolygon(regularPolygon(8, rc, M_PI/8.0));
        } else if (s == QLatin1String("doubleoctagon")) {
            painter->drawPolygon(regularPolygon(8, rc, M_PI/8.0));
            painter->drawPolygon(regularPolygon(8, rc.adjusted(4,4,-4,-4), M_PI/8.0));
        } else if (s == QLatin1String("tripleoctagon")) {
            painter->drawPolygon(regularPolygon(8, rc, M_PI/8.0));
            painter->drawPolygon(regularPolygon(8, rc.adjusted(4,4,-4,-4), M_PI/8.0));
            painter->drawPolygon(regularPolygon(8, rc.adjusted(8,8,-8,-8), M_PI/8.0));
        } else if (s == QLatin1String("triangle")) {
            QPolygonF p;
            p << QPointF(cx2, rc.top()) << QPointF(rc.right(), rc.bottom())
              << QPointF(rc.left(), rc.bottom());
            painter->drawPolygon(p);
        } else if (s == QLatin1String("invtriangle")) {
            QPolygonF p;
            p << QPointF(rc.left(), rc.top()) << QPointF(rc.right(), rc.top())
              << QPointF(cx2, rc.bottom());
            painter->drawPolygon(p);
        } else if (s == QLatin1String("house")) {
            QPolygonF p;
            p << QPointF(cx2, rc.top()) << QPointF(rc.right(), rc.top()+h2*0.4)
              << QPointF(rc.right(), rc.bottom()) << QPointF(rc.left(), rc.bottom())
              << QPointF(rc.left(), rc.top()+h2*0.4);
            painter->drawPolygon(p);
        } else if (s == QLatin1String("invhouse")) {
            QPolygonF p;
            p << QPointF(rc.left(), rc.top()) << QPointF(rc.right(), rc.top())
              << QPointF(rc.right(), rc.bottom()-h2*0.4)
              << QPointF(cx2, rc.bottom())
              << QPointF(rc.left(), rc.bottom()-h2*0.4);
            painter->drawPolygon(p);
        } else if (s == QLatin1String("trapezium")) {
            const qreal sk = w2*0.2;
            QPolygonF p;
            p << QPointF(rc.left()+sk, rc.top()) << QPointF(rc.right()-sk, rc.top())
              << QPointF(rc.right(), rc.bottom()) << QPointF(rc.left(), rc.bottom());
            painter->drawPolygon(p);
        } else if (s == QLatin1String("invtrapezium")) {
            const qreal sk = w2*0.2;
            QPolygonF p;
            p << QPointF(rc.left(), rc.top()) << QPointF(rc.right(), rc.top())
              << QPointF(rc.right()-sk, rc.bottom()) << QPointF(rc.left()+sk, rc.bottom());
            painter->drawPolygon(p);
        } else if (s == QLatin1String("mcircle")) {
            painter->drawEllipse(rc);
            painter->drawLine(QPointF(rc.left()+w2*0.2, cy2), QPointF(rc.right()-w2*0.2, cy2));
            painter->drawLine(QPointF(cx2, rc.top()+h2*0.2), QPointF(cx2, rc.bottom()-h2*0.2));
        } else if (s == QLatin1String("star")) {
            QPolygonF p;
            for (int i = 0; i < 10; ++i) {
                const double a  = M_PI/2.0 + M_PI*i/5.0;
                const double rr = (i%2==0) ? 1.0 : 0.4;
                p << QPointF(cx2+(w2/2)*rr*std::cos(a), cy2-(h2/2)*rr*std::sin(a));
            }
            painter->drawPolygon(p);
        } else if (s == QLatin1String("cylinder")) {
            const qreal ry2 = h2*0.15;
            painter->drawRect(QRectF(rc.left(), rc.top()+ry2, w2, h2-2*ry2));
            painter->drawEllipse(QRectF(rc.left(), rc.top(), w2, 2*ry2));
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(QRectF(rc.left(), rc.bottom()-2*ry2, w2, 2*ry2));
            painter->setBrush(fill);
        } else if (s == QLatin1String("note")) {
            const qreal fold = std::min(w2,h2)*0.2;
            QPainterPath pth;
            pth.moveTo(rc.left(), rc.top());
            pth.lineTo(rc.right()-fold, rc.top());
            pth.lineTo(rc.right(), rc.top()+fold);
            pth.lineTo(rc.right(), rc.bottom());
            pth.lineTo(rc.left(), rc.bottom());
            pth.closeSubpath();
            painter->drawPath(pth);
            painter->drawLine(QPointF(rc.right()-fold, rc.top()), QPointF(rc.right()-fold, rc.top()+fold));
            painter->drawLine(QPointF(rc.right()-fold, rc.top()+fold), QPointF(rc.right(), rc.top()+fold));
        } else if (s == QLatin1String("tab")) {
            const qreal tw = w2*0.35, th = h2*0.2;
            QPainterPath pth;
            pth.moveTo(rc.left(), rc.top()+th);
            pth.lineTo(rc.left()+tw, rc.top()+th);
            pth.lineTo(rc.left()+tw, rc.top());
            pth.lineTo(rc.left()+tw*1.5, rc.top());
            pth.lineTo(rc.left()+tw*1.5, rc.top()+th);
            pth.lineTo(rc.right(), rc.top()+th);
            pth.lineTo(rc.right(), rc.bottom());
            pth.lineTo(rc.left(), rc.bottom());
            pth.closeSubpath();
            painter->drawPath(pth);
        } else if (s == QLatin1String("folder")) {
            const qreal fw = w2*0.4, fh = h2*0.18;
            QPainterPath pth;
            pth.moveTo(rc.left(), rc.top()+fh);
            pth.lineTo(rc.left()+fw, rc.top()+fh);
            pth.lineTo(rc.left()+fw*1.3, rc.top());
            pth.lineTo(rc.right(), rc.top());
            pth.lineTo(rc.right(), rc.bottom());
            pth.lineTo(rc.left(), rc.bottom());
            pth.closeSubpath();
            painter->drawPath(pth);
            painter->drawLine(QPointF(rc.left(), rc.top()+fh), QPointF(rc.right(), rc.top()+fh));
        } else if (s == QLatin1String("box3d")) {
            const qreal off = std::min(w2,h2)*0.15;
            painter->drawRect(rc);
            QPolygonF top;
            top << QPointF(rc.left(), rc.top()) << QPointF(rc.left()+off, rc.top()-off)
                << QPointF(rc.right()+off, rc.top()-off) << QPointF(rc.right(), rc.top());
            painter->drawPolygon(top);
            QPolygonF side;
            side << QPointF(rc.right(), rc.top()) << QPointF(rc.right()+off, rc.top()-off)
                 << QPointF(rc.right()+off, rc.bottom()-off) << QPointF(rc.right(), rc.bottom());
            painter->drawPolygon(side);
        } else if (s == QLatin1String("component")) {
            const qreal bw = w2*0.2, bh = h2*0.15, bg = h2*0.3;
            painter->drawRect(rc);
            painter->drawRect(QRectF(rc.left()-bw*0.5, rc.top()+bg, bw, bh));
            painter->drawRect(QRectF(rc.left()-bw*0.5, rc.top()+bg*2, bw, bh));
        } else if (s == QLatin1String("polygon")) {
            painter->drawPolygon(regularPolygon(4, rc));
        } else if (s == QLatin1String("plain") || s == QLatin1String("none")) {
            // no border
        } else if (s == QLatin1String("underline")) {
            painter->setBrush(Qt::NoBrush);
            painter->drawLine(QPointF(rc.left(), rc.bottom()), QPointF(rc.right(), rc.bottom()));
        } else if (s == QLatin1String("ellipse") || s.isEmpty()) {
            painter->drawEllipse(rc);
        } else {
            // bio shapes and all unrecognised → rectangle
            if (hasRounded) painter->drawRoundedRect(rc, 8, 8);
            else            painter->drawRect(rc);
        }
    };

    drawShape(r);

    // Additional peripheries (extra borders inset)
    if (m_peripheries > 1) {
        const qreal step = 4.0;
        painter->setBrush(Qt::NoBrush);
        for (int p = 1; p < m_peripheries; ++p)
            drawShape(r.adjusted(p*step, p*step, -p*step, -p*step));
    }

    // Diagonals decoration
    if (hasDiagonals) {
        painter->setPen(pen);
        painter->drawLine(r.topLeft(), r.bottomRight());
        painter->drawLine(r.topRight(), r.bottomLeft());
    }

    // Label
    QColor fc = parseColor(m_fontcolor);
    if (!fc.isValid()) fc = Qt::black;
    painter->setPen(fc);

    QFont font;
    if (!m_fontname.isEmpty()) font.setFamily(m_fontname);
    font.setPointSizeF(m_fontsize > 0 ? m_fontsize : 14.0);
    painter->setFont(font);
    painter->drawText(r, Qt::AlignCenter | Qt::TextWordWrap, m_label);
}

QVariant NodeItem::itemChange(GraphicsItemChange change, const QVariant &value) {
    if (change == ItemPositionChange && m_canvas && m_canvas->snapEnabled())
        return m_canvas->snapToGrid(value.toPointF());
    if (change == ItemPositionHasChanged) {
        for (EdgeItem *e : std::as_const(m_edges)) {
            e->updatePos();
            if (e->labelItem()) e->labelItem()->syncToMidpoint();
        }
        if (m_canvas && !m_canvas->m_loading && !m_canvas->m_userHasMoved) {
            m_canvas->m_userHasMoved  = true;
            m_canvas->m_userMovedNode = true;
            GraphCanvas *c = m_canvas;
            QTimer::singleShot(800, c, [c]() { emit c->requestManualLayout(); });
        }
    }
    return QGraphicsItem::itemChange(change, value);
}

void NodeItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) {
    if (m_canvas) m_canvas->editNodeProperties(this);
    QGraphicsItem::mouseDoubleClickEvent(event);
}

void NodeItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
    if (!m_canvas) return;
    setSelected(true);
    QMenu menu;
    QAction *propsAct     = menu.addAction(QStringLiteral("Properties..."));
    menu.addSeparator();
    QAction *connectAct   = menu.addAction(QStringLiteral("Connect to..."));
    menu.addSeparator();
    QAction *deleteAct    = menu.addAction(QStringLiteral("Delete Node"));

    QAction *chosen = menu.exec(event->screenPos());
    if (!chosen) return;
    if (chosen == propsAct) {
        m_canvas->editNodeProperties(this);
    } else if (chosen == connectAct) {
        m_canvas->startConnecting(this);
    } else if (chosen == deleteAct) {
        const QString display = m_label.isEmpty() ? m_name : m_label;
        if (QMessageBox::question(m_canvas, QStringLiteral("Delete Node"),
                QStringLiteral("Delete node '%1'?").arg(display),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            GraphCanvas *canvas = m_canvas;
            NodeItem    *self   = this;
            QTimer::singleShot(0, canvas, [canvas, self]() { canvas->deleteNode(self); });
        }
    }
}

// ── EdgeLabelItem ─────────────────────────────────────────────────────────────

EdgeLabelItem::EdgeLabelItem(const QString &text, EdgeItem *edge,
                              GraphCanvas *canvas, QGraphicsItem *parent)
    : QGraphicsItem(parent), m_text(text), m_edge(edge), m_canvas(canvas)
{
    setFlags(ItemIsMovable | ItemSendsGeometryChanges | ItemIsSelectable);
    setZValue(2.0);
}

void EdgeLabelItem::syncToMidpoint() {
    if (!m_edge || !m_edge->tail() || !m_edge->head()) return;
    const QLineF line(m_edge->tail()->mapToScene(m_edge->tail()->boundingRect().center()),
                      m_edge->head()->mapToScene(m_edge->head()->boundingRect().center()));
    setPos(line.center());
}

QRectF EdgeLabelItem::boundingRect() const {
    const QFontMetricsF fm{QFont{}};
    const QSizeF sz = fm.boundingRect(m_text).size() + QSizeF(6, 4);
    return QRectF(-sz.width()/2, -sz.height()/2, sz.width(), sz.height());
}

void EdgeLabelItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF r = boundingRect();
    const bool highlighted = isSelected() || (m_edge && m_edge->isSelected());

    // Leader line from label center (0,0) to edge midpoint in item coords
    if (m_edge && m_edge->tail() && m_edge->head()) {
        const QLineF edgeLine(
            m_edge->tail()->mapToScene(m_edge->tail()->boundingRect().center()),
            m_edge->head()->mapToScene(m_edge->head()->boundingRect().center()));
        const QPointF midScene = edgeLine.center();
        const QPointF midLocal = mapFromScene(midScene);
        // Only draw if label is not sitting directly on the midpoint
        if (QLineF(QPointF(0,0), midLocal).length() > 6.0) {
            QPen leaderPen(QColor(120, 120, 120, 160), 0.8, Qt::DashLine);
            leaderPen.setDashPattern({3.0, 3.0});
            painter->setPen(leaderPen);
            painter->drawLine(QPointF(0, 0), midLocal);
        }
    }

    // Background box
    painter->setBrush(highlighted ? QColor(200, 220, 255, 220) : QColor(255, 255, 255, 210));
    painter->setPen(highlighted ? QPen(QColor(0, 100, 220), 1.5) : Qt::NoPen);
    painter->drawRect(r);

    painter->setPen(Qt::black);
    painter->drawText(r, Qt::AlignCenter, m_text);
}

QVariant EdgeLabelItem::itemChange(GraphicsItemChange change, const QVariant &value) {
    if (change == ItemPositionHasChanged) {
        if (scene()) scene()->update();
        if (m_canvas) m_canvas->scheduleWriteBack();
    }
    if (change == ItemSelectedHasChanged && m_edge) {
        const bool sel = value.toBool();
        if (m_edge->isSelected() != sel) m_edge->setSelected(sel);
        m_edge->update();
    }
    return QGraphicsItem::itemChange(change, value);
}

void EdgeLabelItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) {
    if (m_canvas && m_edge) m_canvas->editEdgeProperties(m_edge);
    QGraphicsItem::mouseDoubleClickEvent(event);
}

void EdgeLabelItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
    if (!m_canvas || !m_edge) return;
    setSelected(true);
    QMenu menu;
    QAction *propsAct = menu.addAction(QStringLiteral("Edge Properties..."));
    QAction *chosen   = menu.exec(event->screenPos());
    if (chosen == propsAct) m_canvas->editEdgeProperties(m_edge);
}

// Returns the point where `line` crosses a side of `rect`, or `fallback` if
// there is no bounded intersection (e.g. line starts inside rect).
static QPointF lineRectBorder(const QLineF &line, const QRectF &rect,
                               const QPointF &fallback) {
    const QLineF sides[4] = {
        {rect.topLeft(),     rect.topRight()   },
        {rect.topRight(),    rect.bottomRight() },
        {rect.bottomRight(), rect.bottomLeft()  },
        {rect.bottomLeft(),  rect.topLeft()     },
    };
    QPointF pt;
    for (const QLineF &side : sides)
        if (line.intersects(side, &pt) == QLineF::BoundedIntersection)
            return pt;
    return fallback;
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
    const bool sel  = isSelected();
    const QColor col   = sel ? QColor(0, 100, 220) : edgeCol;
    const double width = sel ? std::max(m_penwidth + 2.0, 3.5) : m_penwidth;

    QPen pen(col, width);
    pen.setCapStyle(Qt::FlatCap);
    if (m_style == QLatin1String("dashed"))
        pen.setStyle(Qt::DashLine);
    else if (m_style == QLatin1String("dotted"))
        pen.setStyle(Qt::DotLine);
    else if (m_style == QLatin1String("bold"))
        pen.setWidthF(m_penwidth * 2.5);
    painter->setPen(pen);
    painter->drawLine(m_line);

    const double angle = std::atan2(-m_line.dy(), m_line.dx());
    const bool fwd = (m_arrowdir != QLatin1String("none") && m_arrowdir != QLatin1String("back"));
    const bool bwd = (m_arrowdir == QLatin1String("both") || m_arrowdir == QLatin1String("back"));
    // Place arrow tips at the node border, not the node center (which is hidden
    // under the node shape because nodes have a higher z-value than edges).
    if (fwd) {
        const QPointF tip = lineRectBorder(
            QLineF(m_line.p1(), m_line.p2()), m_head->sceneBoundingRect(), m_line.p2());
        drawArrowTip(painter, tip, angle, m_arrowhead, col);
    }
    if (bwd) {
        const QPointF tip = lineRectBorder(
            QLineF(m_line.p2(), m_line.p1()), m_tail->sceneBoundingRect(), m_line.p1());
        drawArrowTip(painter, tip, angle + M_PI, m_arrowhead, col);
    }
}

void EdgeItem::drawArrowTip(QPainter *painter, const QPointF &tip,
                              double angle, const QString &style,
                              const QColor &col) const {
    const double aa = M_PI / 7.0;
    const QPointF L(tip.x() - kArrowSize*std::cos(angle-aa), tip.y() + kArrowSize*std::sin(angle-aa));
    const QPointF R(tip.x() - kArrowSize*std::cos(angle+aa), tip.y() + kArrowSize*std::sin(angle+aa));
    const QString st = style.toLower();

    if (st == QLatin1String("none")) {
        return;
    } else if (st == QLatin1String("dot")) {
        const double rd = kArrowSize*0.4;
        const QPointF c(tip.x()-kArrowSize*std::cos(angle), tip.y()+kArrowSize*std::sin(angle));
        painter->setPen(QPen(col, 1.5)); painter->setBrush(col);
        painter->drawEllipse(c, rd, rd);
    } else if (st == QLatin1String("odot")) {
        const double rd = kArrowSize*0.4;
        const QPointF c(tip.x()-kArrowSize*std::cos(angle), tip.y()+kArrowSize*std::sin(angle));
        painter->setPen(QPen(col, 1.5)); painter->setBrush(Qt::white);
        painter->drawEllipse(c, rd, rd);
    } else if (st == QLatin1String("empty") || st == QLatin1String("open")) {
        painter->setPen(QPen(col, 1.5)); painter->setBrush(Qt::white);
        painter->drawPolygon(QPolygonF() << tip << L << R);
    } else if (st == QLatin1String("inv")) {
        const QPointF base(tip.x()-2*kArrowSize*std::cos(angle), tip.y()+2*kArrowSize*std::sin(angle));
        painter->setBrush(col); painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << base << L << R);
    } else if (st == QLatin1String("diamond")) {
        const QPointF far(tip.x()-2*kArrowSize*std::cos(angle), tip.y()+2*kArrowSize*std::sin(angle));
        painter->setBrush(col); painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << tip << L << far << R);
    } else if (st == QLatin1String("box")) {
        const QPointF BL(L.x()-kArrowSize*std::cos(angle), L.y()+kArrowSize*std::sin(angle));
        const QPointF BR(R.x()-kArrowSize*std::cos(angle), R.y()+kArrowSize*std::sin(angle));
        painter->setBrush(col); painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << tip << L << BL << BR << R);
    } else if (st == QLatin1String("vee") || st == QLatin1String("curve") || st == QLatin1String("icurve")) {
        painter->setPen(QPen(col, 1.5)); painter->setBrush(Qt::NoBrush);
        painter->drawPolyline(QPolygonF() << L << tip << R);
    } else if (st == QLatin1String("tee")) {
        painter->setPen(QPen(col, 2.0));
        painter->drawLine(L, R);
    } else if (st == QLatin1String("crow")) {
        const QPointF far(tip.x()-kArrowSize*std::cos(angle), tip.y()+kArrowSize*std::sin(angle));
        painter->setPen(QPen(col, 1.5)); painter->setBrush(Qt::NoBrush);
        painter->drawLine(tip, L); painter->drawLine(tip, R);
        painter->drawLine(far, L); painter->drawLine(far, R);
    } else {
        painter->setBrush(col); painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF() << tip << L << R);
    }
}

void EdgeItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) {
    if (m_canvas) m_canvas->editEdgeProperties(this);
    QGraphicsItem::mouseDoubleClickEvent(event);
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
        const QString tl = m_tail->label().isEmpty() ? m_tail->name() : m_tail->label();
        const QString hl = m_head->label().isEmpty() ? m_head->name() : m_head->label();
        if (QMessageBox::question(m_canvas, QStringLiteral("Delete Edge"),
                QStringLiteral("Delete edge '%1' → '%2'?").arg(tl, hl),
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            GraphCanvas *canvas = m_canvas;
            EdgeItem    *self   = this;
            QTimer::singleShot(0, canvas, [canvas, self]() { canvas->deleteEdge(self); });
        }
    }
}

QVariant EdgeItem::itemChange(GraphicsItemChange change, const QVariant &value) {
    if (change == ItemSelectedHasChanged && m_labelItem) {
        const bool sel = value.toBool();
        if (m_labelItem->isSelected() != sel) m_labelItem->setSelected(sel);
        m_labelItem->update();
    }
    return QGraphicsItem::itemChange(change, value);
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
    if (event->button() == Qt::LeftButton) {
        m_preDragPositions.clear();
        for (QGraphicsItem *gi : scene()->selectedItems()) {
            if (auto *ni = dynamic_cast<NodeItem *>(gi))
                m_preDragPositions[ni->name()] = ni->pos();
        }
        // Also capture the item under the cursor if not yet selected
        if (QGraphicsItem *gi = itemAt(event->pos())) {
            if (auto *ni = dynamic_cast<NodeItem *>(gi))
                m_preDragPositions.insert(ni->name(), ni->pos());
        }
    }
    QGraphicsView::mousePressEvent(event);
}

void CanvasView::mouseReleaseEvent(QMouseEvent *event) {
    QGraphicsView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton && !m_preDragPositions.isEmpty()) {
        QMap<QString, QPointF> after;
        bool moved = false;
        for (auto it = m_preDragPositions.constBegin(); it != m_preDragPositions.constEnd(); ++it) {
            NodeItem *ni = m_canvas->nodeItem(it.key());
            if (!ni) continue;
            after[it.key()] = ni->pos();
            if (ni->pos() != it.value()) moved = true;
        }
        if (moved)
            m_canvas->pushUndoCommand(new MoveNodeCommand(m_canvas, m_preDragPositions, after));
        else
            m_canvas->scheduleWriteBack();
        m_preDragPositions.clear();
    }
}

void CanvasView::contextMenuEvent(QContextMenuEvent *event) {
    QGraphicsItem *item = itemAt(event->pos());
    if (item) { QGraphicsView::contextMenuEvent(event); return; }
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
        const int sz = QInputDialog::getInt(m_canvas, QStringLiteral("Set Grid Size"),
            QStringLiteral("Grid spacing (px):"), m_canvas->gridSize(), 5, 200, 5, &ok);
        if (ok) m_canvas->setGridSize(sz);
    }
}

void CanvasView::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape && m_canvas->m_connectingFrom) {
        m_canvas->cancelConnecting(); return;
    }
    if (event->matches(QKeySequence::Undo)) {
        m_canvas->m_undoStack->undo(); return;
    }
    if (event->matches(QKeySequence::Redo)) {
        m_canvas->m_undoStack->redo(); return;
    }
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        const QList<QGraphicsItem *> sel = scene()->selectedItems();
        for (QGraphicsItem *gi : sel) {
            if (auto *ni = dynamic_cast<NodeItem *>(gi)) {
                m_canvas->deleteNode(ni); break;
            } else if (auto *ei = dynamic_cast<EdgeItem *>(gi)) {
                m_canvas->deleteEdge(ei); break;
            }
        }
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

    m_undoStack = new QUndoStack(this);
    m_undoStack->setUndoLimit(100);

    QMenu *editMenu = menuBar()->addMenu(tr("Edit"));
    QAction *undoAct = m_undoStack->createUndoAction(this, tr("Undo"));
    undoAct->setShortcut(QKeySequence::Undo);
    QAction *redoAct = m_undoStack->createRedoAction(this, tr("Redo"));
    redoAct->setShortcut(QKeySequence::Redo);
    editMenu->addAction(undoAct);
    editMenu->addAction(redoAct);

    addToolBar(tr("Canvas"))->addAction(tr("Sync to Editor"), this, &GraphCanvas::writeBack);

    m_writeTimer = new QTimer(this);
    m_writeTimer->setSingleShot(true);
    connect(m_writeTimer, &QTimer::timeout, this, &GraphCanvas::writeBack);

    m_layoutLabel = new QLabel(tr("Layout: —"), this);
    statusBar()->addPermanentWidget(m_layoutLabel);

    setWindowTitle(tr("Interactive Canvas"));
    setWindowIcon(QIcon(QStringLiteral(":/images/icon.png")));
    resize(640, 480);
}

void GraphCanvas::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    // loadGraph() always schedules a deferred fitInView; this handles the case
    // where show() fires *after* loadGraph()'s timer has already executed (e.g.
    // when the subwindow was hidden and then re-shown without a new loadGraph).
    if (m_firstShow && !m_scene->sceneRect().isEmpty()) {
        m_firstShow = false;
        QTimer::singleShot(0, this, [this]() {
            const QRectF items = m_scene->itemsBoundingRect();
            if (!items.isEmpty()) {
                m_view->resetTransform();
                m_view->fitInView(items.adjusted(-20, -20, 20, 20), Qt::KeepAspectRatio);
            }
        });
    }
}

void GraphCanvas::loadGraph(Agraph_t *g, bool clearUndoHistory) {
    m_loading = true;
    if (clearUndoHistory)
        m_undoStack->clear();
    // Break EdgeItem ↔ EdgeLabelItem cross-references before clearing the scene.
    // QGraphicsScene::clear() deletes items in arbitrary order; without this,
    // an EdgeLabelItem whose m_edge was already deleted will be accessed via
    // itemChange/paint callbacks during the deletion of the second item → crash.
    for (EdgeItem *e : std::as_const(m_edgeItems)) {
        if (EdgeLabelItem *lbl = e->labelItem()) {
            lbl->detach();          // sets lbl->m_edge = nullptr
            e->setLabelItem(nullptr);
        }
    }
    m_scene->clear();
    m_nodeItems.clear();
    m_edgeItems.clear();
    m_connectingFrom = nullptr;
    m_firstShow = true;
    m_userHasMoved = false;

    if (!g || !AGDATA(g)) { m_loading = false; return; }

    m_originalDot = graphToDotString(g);
    {
        const char *gname = agnameof(g);
        m_graphName = gname ? QString::fromUtf8(gname) : QStringLiteral("G");
        const bool dir    = agisdirected(g) != 0;
        const bool strict = agisstrict(g)   != 0;
        m_graphDesc = dir ? (strict ? Agstrictdirected   : Agdirected)
                          : (strict ? Agstrictundirected : Agundirected);
    }

    const boxf bb = GD_bb(g);
    m_bbLLx = bb.LL.x;
    m_bbURy = bb.UR.y;
    // Guard: if the bounding box is absurdly large (corrupt pos cascade), reset
    // to zero so writeBack doesn't amplify the error further.
    if (std::fabs(m_bbLLx) > 100000.0 || m_bbURy > 100000.0 || m_bbURy < 0.0) {
        qWarning("loadGraph: bounding box looks corrupt (LL=%g,%g UR=%g,%g) — resetting",
                 bb.LL.x, bb.LL.y, bb.UR.x, bb.UR.y);
        m_bbLLx = 0.0;
        m_bbURy = bb.UR.y - bb.LL.y; // use height as a safe approximation
    }
    m_scene->setSceneRect(-10.0, -10.0, (bb.UR.x - bb.LL.x)+20.0, (bb.UR.y - bb.LL.y)+20.0);

    // --- Nodes ---
    // Keys we handle explicitly (not put in dotAttrs)
    static const QSet<QString> kExplicit = {
        QStringLiteral("label"),  QStringLiteral("shape"), QStringLiteral("pos"),
        QStringLiteral("fillcolor"), QStringLiteral("color"),  QStringLiteral("fontcolor"),
        QStringLiteral("fontname"),  QStringLiteral("fontsize"), QStringLiteral("style"),
        QStringLiteral("peripheries"), QStringLiteral("width"), QStringLiteral("height"),
    };

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        if (!AGDATA(n)) continue;
        const pointf coord = ND_coord(n);
        const double w  = ND_width(n) * 72.0;
        const double h  = ND_height(n) * 72.0;
        const double sx = coord.x - bb.LL.x - w/2.0;
        const double sy = bb.UR.y - coord.y  - h/2.0;
        const QString nodeName = QString::fromUtf8(agnameof(n));

        char labelKey[] = "label";
        char shapeKey[] = "shape";
        char *lv = agget(n, labelKey);
        const QString label = (lv && lv[0] && std::strcmp(lv, "\\N") != 0)
            ? QString::fromUtf8(lv) : nodeName;
        char *sv = agget(n, shapeKey);
        const QString shape = (sv && sv[0]) ? QString::fromUtf8(sv) : QStringLiteral("ellipse");

        NodeItem *item = new NodeItem(nodeName, label, w, h, shape, this);

        // Read visual attributes
        auto gs = [&n](char *key, const QString &def) -> QString {
            char *v = agget(n, key);
            return (v && v[0]) ? QString::fromUtf8(v) : def;
        };
        auto gd = [&n](char *key, double def) -> double {
            char *v = agget(n, key);
            if (!v || !v[0]) return def;
            bool ok; double d = QString::fromUtf8(v).toDouble(&ok);
            return ok ? d : def;
        };
        auto gi = [&n](char *key, int def) -> int {
            char *v = agget(n, key);
            if (!v || !v[0]) return def;
            bool ok; int i = QString::fromUtf8(v).toInt(&ok);
            return ok ? i : def;
        };

        char fillcolorKey[]  = "fillcolor";
        char colorKey[]      = "color";
        char fontcolorKey[]  = "fontcolor";
        char fontnameKey[]   = "fontname";
        char fontsizeKey[]   = "fontsize";
        char styleKey[]      = "style";
        char peripheriesKey[]= "peripheries";

        item->setFillcolor  (gs(fillcolorKey,   QStringLiteral("white")));
        item->setBordercolor(gs(colorKey,        QStringLiteral("black")));
        item->setFontcolor  (gs(fontcolorKey,    QStringLiteral("black")));
        item->setFontname   (gs(fontnameKey,     QStringLiteral("")));
        item->setFontsize   (gd(fontsizeKey,     14.0));
        item->setNodeStyle  (gs(styleKey,        QStringLiteral("")));
        item->setPeripheries(gi(peripheriesKey,  1));

        // Passthrough attrs
        for (Agsym_t *sym = agnxtattr(g, AGNODE, nullptr); sym; sym = agnxtattr(g, AGNODE, sym)) {
            const QString key = QString::fromUtf8(sym->name);
            if (kExplicit.contains(key)) continue;
            char *v = agget(n, sym->name);
            if (v && v[0]) item->setDotAttr(key, QString::fromUtf8(v));
        }

        item->setPos(sx, sy);
        m_scene->addItem(item);
        m_nodeItems[nodeName] = item;
    }

    // --- Edges ---
    char eLabelKey[]      = "label";
    char eColorKey[]      = "color";
    char ePenwidthKey[]   = "penwidth";
    char eStyleKey[]      = "style";
    char eArrowheadKey[]  = "arrowhead";
    char eDirKey[]        = "dir";
    char eWeightKey[]     = "weight";
    char eConstraintKey[] = "constraint";
    char eLpKey[]         = "lp";

    for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n)) {
        for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e)) {
            const QString tName = QString::fromUtf8(agnameof(agtail(e)));
            const QString hName = QString::fromUtf8(agnameof(aghead(e)));
            NodeItem *tail = m_nodeItems.value(tName);
            NodeItem *head = m_nodeItems.value(hName);
            if (!tail || !head || tail == head) continue;

            EdgeItem *edge = new EdgeItem(tail, head, this);

            auto gs = [&e](char *key, const QString &def) -> QString {
                char *v = agget(e, key);
                return (v && v[0]) ? QString::fromUtf8(v) : def;
            };
            auto gd = [&e](char *key, double def) -> double {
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

            // Edge label item
            const QString edgeLabel = edge->edgeLabel();
            if (!edgeLabel.isEmpty()) {
                EdgeLabelItem *lbl = new EdgeLabelItem(edgeLabel, edge, this);
                char *lpv = agget(e, eLpKey);
                if (lpv && lpv[0]) {
                    double lpx = 0, lpy = 0;
                    if (std::sscanf(lpv, "%lf,%lf", &lpx, &lpy) == 2)
                        lbl->setPos(lpx - m_bbLLx, m_bbURy - lpy);
                    else
                        lbl->syncToMidpoint();
                } else {
                    lbl->syncToMidpoint();
                }
                m_scene->addItem(lbl);
                edge->setLabelItem(lbl);
            }

            m_scene->addItem(edge);
            m_edgeItems.append(edge);
            tail->addEdge(edge);
            head->addEdge(edge);
        }
    }

    m_loading = false;

    // Always rescale the view to fit the new scene content.  The deferred call
    // lets pending show/resize events settle so the viewport has its final size.
    // resetTransform() clears any zoom the user may have applied previously so
    // fitInView always starts from a clean transform.
    QTimer::singleShot(0, this, [this]() {
        const QRectF items = m_scene->itemsBoundingRect();
        if (!items.isEmpty()) {
            m_view->resetTransform();
            m_view->fitInView(items.adjusted(-20, -20, 20, 20), Qt::KeepAspectRatio);
        }
        m_firstShow = false;
    });
}

// ── write-back ────────────────────────────────────────────────────────────────

void GraphCanvas::scheduleWriteBack() { m_writeTimer->start(150); }
void GraphCanvas::flushWriteBack()    { m_writeTimer->stop(); writeBack(); }

void GraphCanvas::pushUndoCommand(QUndoCommand *cmd) {
    m_undoStack->push(cmd);
}

// ── Internal scene helpers (used by undo commands) ────────────────────────────

NodeItem *GraphCanvas::_addNodeFromSnapshot(const NodeSnapshot &s) {
    if (m_nodeItems.contains(s.name)) return m_nodeItems.value(s.name);
    auto *item = new NodeItem(s.name, s.label, s.width, s.height, s.shape, this);
    item->setFillcolor  (s.fillcolor);
    item->setBordercolor(s.bordercolor);
    item->setFontcolor  (s.fontcolor);
    item->setFontname   (s.fontname);
    item->setFontsize   (s.fontsize);
    item->setNodeStyle  (s.nodeStyle);
    item->setPeripheries(s.peripheries);
    for (auto it = s.dotAttrs.constBegin(); it != s.dotAttrs.constEnd(); ++it)
        item->setDotAttr(it.key(), it.value());
    bool wasLoading = m_loading; m_loading = true;
    item->setPos(s.pos);
    m_loading = wasLoading;
    m_scene->addItem(item);
    m_nodeItems[s.name] = item;
    return item;
}

void GraphCanvas::_removeNodeItem(const QString &name) {
    NodeItem *node = m_nodeItems.value(name);
    if (!node) return;
    const QVector<EdgeItem *> edgesCopy = node->edges();
    for (EdgeItem *e : edgesCopy) _removeEdgeItem(e);
    m_nodeItems.remove(name);
    m_scene->removeItem(node);
    delete node;
    m_scene->update();
}

EdgeItem *GraphCanvas::_addEdgeFromSnapshot(const EdgeSnapshot &s) {
    NodeItem *tail = m_nodeItems.value(s.tailName);
    NodeItem *head = m_nodeItems.value(s.headName);
    if (!tail || !head) return nullptr;
    // Prevent duplicate
    for (EdgeItem *e : tail->edges())
        if (e->tail() == tail && e->head() == head) return e;
    auto *edge = new EdgeItem(tail, head, this);
    edge->setEdgeLabel   (s.label);
    edge->setEdgeColor   (s.color);
    edge->setEdgePenwidth(s.penwidth);
    edge->setEdgeStyle   (s.style);
    edge->setArrowhead   (s.arrowhead);
    edge->setArrowdir    (s.arrowdir);
    edge->setEdgeWeight  (s.weight);
    edge->setConstraint  (s.constraint);
    if (!s.label.isEmpty()) {
        auto *lbl = new EdgeLabelItem(s.label, edge, this);
        if (s.hasLabelItem) lbl->setPos(s.labelPos);
        else                lbl->syncToMidpoint();
        m_scene->addItem(lbl);
        edge->setLabelItem(lbl);
    }
    m_scene->addItem(edge);
    m_edgeItems.append(edge);
    tail->addEdge(edge);
    head->addEdge(edge);
    return edge;
}

void GraphCanvas::_removeEdgeItem(EdgeItem *edge) {
    if (!edge) return;
    if (edge->labelItem()) {
        m_scene->removeItem(edge->labelItem());
        delete edge->labelItem();
        edge->setLabelItem(nullptr);
    }
    edge->tail()->removeEdge(edge);
    edge->head()->removeEdge(edge);
    m_edgeItems.removeAll(edge);
    m_scene->removeItem(edge);
    delete edge;
    m_scene->update();
}

EdgeItem *GraphCanvas::edgeItemBetween(const QString &tailName, const QString &headName) const {
    NodeItem *tail = m_nodeItems.value(tailName);
    NodeItem *head = m_nodeItems.value(headName);
    if (!tail || !head) return nullptr;
    for (EdgeItem *e : tail->edges())
        if (e->tail() == tail && e->head() == head) return e;
    return nullptr;
}

void GraphCanvas::applyNodeState(const NodeSnapshot &s) {
    NodeItem *item = m_nodeItems.value(s.name);
    if (!item) return;
    item->setLabel    (s.label);
    item->setNodeShape(s.shape);
    item->setFillcolor  (s.fillcolor);
    item->setBordercolor(s.bordercolor);
    item->setFontcolor  (s.fontcolor);
    item->setFontname   (s.fontname);
    item->setFontsize   (s.fontsize);
    item->setNodeStyle  (s.nodeStyle);
    item->setPeripheries(s.peripheries);
    if (qAbs(s.width  - item->boundingRect().width())  > 0.5 ||
        qAbs(s.height - item->boundingRect().height()) > 0.5)
        item->setSize(s.width, s.height);
    if (item->pos() != s.pos) {
        bool wasLoading = m_loading; m_loading = true;
        item->setPos(s.pos);
        m_loading = wasLoading;
        for (EdgeItem *e : item->edges()) {
            e->updatePos();
            if (e->labelItem()) e->labelItem()->syncToMidpoint();
        }
    }
    item->clearDotAttrs();
    for (auto it = s.dotAttrs.constBegin(); it != s.dotAttrs.constEnd(); ++it)
        item->setDotAttr(it.key(), it.value());
    scheduleWriteBack();
}

void GraphCanvas::applyEdgeState(const EdgeSnapshot &s) {
    EdgeItem *e = edgeItemBetween(s.tailName, s.headName);
    if (!e) return;
    e->setEdgeLabel   (s.label);
    e->setEdgeColor   (s.color);
    e->setEdgePenwidth(s.penwidth);
    e->setEdgeStyle   (s.style);
    e->setArrowhead   (s.arrowhead);
    e->setArrowdir    (s.arrowdir);
    e->setEdgeWeight  (s.weight);
    e->setConstraint  (s.constraint);
    if (!s.label.isEmpty()) {
        if (!e->labelItem()) {
            auto *lbl = new EdgeLabelItem(s.label, e, this);
            if (s.hasLabelItem) lbl->setPos(s.labelPos);
            else                lbl->syncToMidpoint();
            m_scene->addItem(lbl);
            e->setLabelItem(lbl);
        } else {
            e->labelItem()->setText(s.label);
            if (s.hasLabelItem) e->labelItem()->setPos(s.labelPos);
        }
    } else if (e->labelItem()) {
        m_scene->removeItem(e->labelItem());
        delete e->labelItem();
        e->setLabelItem(nullptr);
    }
    scheduleWriteBack();
}

void GraphCanvas::setLayoutIndicator(const QString &name) {
    if (m_layoutLabel)
        m_layoutLabel->setText(tr("Layout: ") + name);
}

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

    // Node attributes
    char posKey[]         = "pos";       char posDef[]         = "";
    char lblKey[]         = "label";     char lblDef[]         = "\\N";
    char shpKey[]         = "shape";     char shpDef[]         = "ellipse";
    char fillKey[]        = "fillcolor"; char fillDef[]        = "";
    char brdKey[]         = "color";     char brdDef[]         = "";
    char fcKey[]          = "fontcolor"; char fcDef[]          = "";
    char fnKey[]          = "fontname";  char fnDef[]          = "";
    char fsKey[]          = "fontsize";  char fsDef[]          = "";
    char stKey[]          = "style";     char stDef[]          = "";
    char periKey[]        = "peripheries"; char periDef[]      = "";
    agattr(g, AGNODE, posKey,   posDef);
    agattr(g, AGNODE, lblKey,   lblDef);
    agattr(g, AGNODE, shpKey,   shpDef);
    agattr(g, AGNODE, fillKey,  fillDef);
    agattr(g, AGNODE, brdKey,   brdDef);
    agattr(g, AGNODE, fcKey,    fcDef);
    agattr(g, AGNODE, fnKey,    fnDef);
    agattr(g, AGNODE, fsKey,    fsDef);
    agattr(g, AGNODE, stKey,    stDef);
    agattr(g, AGNODE, periKey,  periDef);

    // Edge attributes
    char eLblKey[]   = "label";      char eLblDef[]   = "";
    char eClrKey[]   = "color";      char eClrDef[]   = "";
    char ePwKey[]    = "penwidth";   char ePwDef[]    = "";
    char eStKey[]    = "style";      char eStDef[]    = "";
    char eAhKey[]    = "arrowhead";  char eAhDef[]    = "";
    char eDirKey[]   = "dir";        char eDirDef[]   = "";
    char eWtKey[]    = "weight";     char eWtDef[]    = "";
    char eCnKey[]    = "constraint"; char eCnDef[]    = "";
    char eLpKey[]    = "lp";         char eLpDef[]    = "";
    agattr(g, AGEDGE, eLblKey,  eLblDef);
    agattr(g, AGEDGE, eClrKey,  eClrDef);
    agattr(g, AGEDGE, ePwKey,   ePwDef);
    agattr(g, AGEDGE, eStKey,   eStDef);
    agattr(g, AGEDGE, eAhKey,   eAhDef);
    agattr(g, AGEDGE, eDirKey,  eDirDef);
    agattr(g, AGEDGE, eWtKey,   eWtDef);
    agattr(g, AGEDGE, eCnKey,   eCnDef);
    agattr(g, AGEDGE, eLpKey,   eLpDef);

    // Remove stale nodes
    {
        QVector<Agnode_t *> rem;
        for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n))
            if (!m_nodeItems.contains(QString::fromUtf8(agnameof(n))))
                rem.append(n);
        for (Agnode_t *n : rem) agdelnode(g, n);
    }

    // Update / add nodes
    for (auto it = m_nodeItems.constBegin(); it != m_nodeItems.constEnd(); ++it) {
        const NodeItem *item = it.value();
        QByteArray nb = it.key().toUtf8();
        Agnode_t *n = agnode(g, nb.data(), 1);
        if (!n) continue;

        const QPointF c = item->mapToScene(item->boundingRect().center());
        const double gvX = c.x() + m_bbLLx, gvY = m_bbURy - c.y();
        // Reject positions that look corrupt — writing them would cascade the bug.
        if (std::fabs(gvX) < 10000.0 && std::fabs(gvY) < 10000.0) {
            QByteArray pb = QStringLiteral("%1,%2!").arg(gvX,0,'f',2).arg(gvY,0,'f',2).toLatin1();
            agset(n, posKey, pb.data());
        } else {
            qWarning("writeBack: node %s pos (%g,%g) out of sane range — skipping",
                     nb.constData(), gvX, gvY);
            agset(n, posKey, const_cast<char *>(""));
        }

        QByteArray lb = item->label().toUtf8();          agset(n, lblKey,  lb.data());
        QByteArray sb = item->nodeShape().toUtf8();      agset(n, shpKey,  sb.data());
        QByteArray fb = item->fillcolor().toUtf8();      agset(n, fillKey, fb.data());
        QByteArray bb2= item->bordercolor().toUtf8();    agset(n, brdKey,  bb2.data());
        QByteArray fcb= item->fontcolor().toUtf8();      agset(n, fcKey,   fcb.data());
        { QByteArray fnb = item->fontname().toUtf8();                        agset(n, fnKey,   fnb.data()); }
        { QByteArray fsb = QString::number(item->fontsize(),'f',1).toLatin1(); agset(n, fsKey,   fsb.data()); }
        { QByteArray stb = item->nodeStyle().toUtf8();                        agset(n, stKey,   stb.data()); }
        { QByteArray pb2 = QString::number(item->peripheries()).toLatin1();   agset(n, periKey, pb2.data()); }

        // Passthrough attrs
        for (auto da = item->dotAttrs().constBegin(); da != item->dotAttrs().constEnd(); ++da) {
            QByteArray ak = da.key().toUtf8();
            QByteArray av = da.value().toUtf8();
            // Declare attr if not already
            char *sym = ak.data();
            if (!agattr(g, AGNODE, sym, const_cast<char *>("")))
                agattr(g, AGNODE, sym, const_cast<char *>(""));
            agset(n, sym, av.data());
        }
    }

    // Remove and re-add edges
    {
        QVector<Agedge_t *> rem;
        for (Agnode_t *n = agfstnode(g); n; n = agnxtnode(g, n))
            for (Agedge_t *e = agfstout(g, n); e; e = agnxtout(g, e))
                rem.append(e);
        for (Agedge_t *e : rem) agdeledge(g, e);
    }

    for (EdgeItem *edge : std::as_const(m_edgeItems)) {
        QByteArray tb = edge->tail()->name().toUtf8();
        QByteArray hb = edge->head()->name().toUtf8();
        Agnode_t *t = agnode(g, tb.data(), 0);
        Agnode_t *h = agnode(g, hb.data(), 0);
        if (!t || !h) continue;
        Agedge_t *ae = agedge(g, t, h, nullptr, 1);
        if (!ae) continue;

        { QByteArray v = edge->edgeLabel().toUtf8();                            agset(ae, eLblKey, v.data()); }
        { QByteArray v = edge->edgeColor().toUtf8();                            agset(ae, eClrKey, v.data()); }
        { QByteArray v = QString::number(edge->edgePenwidth(),'f',2).toLatin1(); agset(ae, ePwKey,  v.data()); }
        { QByteArray v = edge->edgeStyle().toUtf8();                            agset(ae, eStKey,  v.data()); }
        { QByteArray v = edge->arrowhead().toUtf8();                            agset(ae, eAhKey,  v.data()); }
        { QByteArray v = edge->arrowdir().toUtf8();                             agset(ae, eDirKey, v.data()); }
        { QByteArray v = QString::number(edge->edgeWeight(),'f',2).toLatin1();  agset(ae, eWtKey,  v.data()); }
        { QByteArray v = edge->constraint() ? QByteArray("true") : QByteArray("false"); agset(ae, eCnKey, v.data()); }

        // lp (edge label position)
        if (edge->labelItem()) {
            const QPointF lpos = edge->labelItem()->pos(); // center in scene
            const double lpx = lpos.x() + m_bbLLx;
            const double lpy = m_bbURy - lpos.y();
            QByteArray lpb = QStringLiteral("%1,%2").arg(lpx,0,'f',2).arg(lpy,0,'f',2).toLatin1();
            agset(ae, eLpKey, lpb.data());
        }
    }

    const QString result = graphToDotString(g);
    agclose(g);
    if (result.isEmpty()) return;
    m_originalDot = result;
    emit dotUpdated(result);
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
    constexpr qreal w = 0.75 * 96.0, h = 0.5 * 96.0;  // DOT default: 0.75 in × 0.5 in at 96 DPI
    NodeSnapshot s;
    s.name  = name;    s.label = name;
    s.shape = QStringLiteral("ellipse");
    s.fillcolor = QStringLiteral("white"); s.bordercolor = QStringLiteral("black");
    s.fontcolor = QStringLiteral("black");
    s.fontsize = 14.0; s.peripheries = 1;
    s.width = w; s.height = h;
    s.pos = scenePos - QPointF(w/2.0, h/2.0);
    pushUndoCommand(new CreateNodeCommand(this, s));
}

void GraphCanvas::deleteNode(NodeItem *node) {
    if (!node) return;
    pushUndoCommand(new DeleteNodeCommand(this, node));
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
    EdgeSnapshot s;
    s.tailName = from->name(); s.headName = to->name();
    s.color = QStringLiteral("black"); s.style = QStringLiteral("solid");
    s.arrowhead = QStringLiteral("normal"); s.arrowdir = QStringLiteral("forward");
    s.penwidth = 1.0; s.weight = 1.0; s.constraint = true;
    pushUndoCommand(new CreateEdgeCommand(this, s));
}

void GraphCanvas::deleteEdge(EdgeItem *edge) {
    if (!edge) return;
    pushUndoCommand(new DeleteEdgeCommand(this, edge));
}

// ── property editing ──────────────────────────────────────────────────────────

void GraphCanvas::editNodeShape(NodeItem *node) {
    // Quick shape — delegate to full properties dialog
    editNodeProperties(node);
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

void GraphCanvas::editNodeProperties(NodeItem *node) {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Node Properties — %1").arg(node->name()));
    dlg.setMinimumWidth(420);
    auto *mainLayout = new QVBoxLayout(&dlg);
    auto *tabs = new QTabWidget(&dlg);

    // ── Tab 1: Appearance ──
    auto *appTab  = new QWidget;
    auto *appForm = new QFormLayout(appTab);

    auto *labelEdit = new QLineEdit(node->label());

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
        QStringLiteral("utr"),           QStringLiteral("rarrow"),
        QStringLiteral("larrow"),        QStringLiteral("lpromoter"),
        QStringLiteral("rpromoter"),
    };
    auto *shapeCombo = new QComboBox;
    shapeCombo->addItems(kShapes);
    { int i = kShapes.indexOf(node->nodeShape()); if (i>=0) shapeCombo->setCurrentIndex(i); }

    // Color pickers (the onChange lambdas are no-ops here; we read values on accept)
    QString newFill   = node->fillcolor();
    QString newBorder = node->bordercolor();
    QString newFont   = node->fontcolor();
    auto *fillW   = makeColorWidget(node->fillcolor(),   &dlg, [&newFill](const QString &c)  { newFill   = c; });
    auto *borderW = makeColorWidget(node->bordercolor(), &dlg, [&newBorder](const QString &c){ newBorder = c; });
    auto *fontW   = makeColorWidget(node->fontcolor(),   &dlg, [&newFont](const QString &c)  { newFont   = c; });

    auto *fontnameEdit = new QLineEdit(node->fontname());
    auto *fontsizeSpin = new QDoubleSpinBox;
    fontsizeSpin->setRange(4, 144); fontsizeSpin->setDecimals(1); fontsizeSpin->setValue(node->fontsize());

    // Style checkboxes
    auto *filledCb    = new QCheckBox(QStringLiteral("filled"));
    auto *dashedCb    = new QCheckBox(QStringLiteral("dashed"));
    auto *dottedCb    = new QCheckBox(QStringLiteral("dotted"));
    auto *boldCb      = new QCheckBox(QStringLiteral("bold"));
    auto *roundedCb   = new QCheckBox(QStringLiteral("rounded"));
    auto *diagonalsCb = new QCheckBox(QStringLiteral("diagonals"));
    const QStringList currentStyle = node->nodeStyle().split(
        QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
    filledCb->setChecked(currentStyle.contains(QStringLiteral("filled"),    Qt::CaseInsensitive));
    dashedCb->setChecked(currentStyle.contains(QStringLiteral("dashed"),    Qt::CaseInsensitive));
    dottedCb->setChecked(currentStyle.contains(QStringLiteral("dotted"),    Qt::CaseInsensitive));
    boldCb->setChecked  (currentStyle.contains(QStringLiteral("bold"),      Qt::CaseInsensitive));
    roundedCb->setChecked(currentStyle.contains(QStringLiteral("rounded"),  Qt::CaseInsensitive));
    diagonalsCb->setChecked(currentStyle.contains(QStringLiteral("diagonals"), Qt::CaseInsensitive));
    auto *styleBox = new QWidget;
    auto *styleHL  = new QHBoxLayout(styleBox);
    styleHL->setContentsMargins(0,0,0,0);
    for (QCheckBox *cb : {filledCb, dashedCb, dottedCb, boldCb, roundedCb, diagonalsCb})
        styleHL->addWidget(cb);
    styleHL->addStretch();

    auto *peripheriesSpin = new QSpinBox;
    peripheriesSpin->setRange(0, 5); peripheriesSpin->setValue(node->peripheries());

    appForm->addRow(tr("Label:"),       labelEdit);
    appForm->addRow(tr("Shape:"),       shapeCombo);
    appForm->addRow(tr("Fill color:"),  fillW);
    appForm->addRow(tr("Border color:"),borderW);
    appForm->addRow(tr("Font color:"),  fontW);
    appForm->addRow(tr("Font name:"),   fontnameEdit);
    appForm->addRow(tr("Font size:"),   fontsizeSpin);
    appForm->addRow(tr("Style:"),       styleBox);
    appForm->addRow(tr("Peripheries:"), peripheriesSpin);

    // ── Tab 2: Geometry ──
    auto *geoTab  = new QWidget;
    auto *geoForm = new QFormLayout(geoTab);

    const QPointF ctr = node->mapToScene(node->boundingRect().center());
    auto *posXSpin = new QDoubleSpinBox; posXSpin->setRange(-99999,99999); posXSpin->setDecimals(1); posXSpin->setValue(ctr.x());
    auto *posYSpin = new QDoubleSpinBox; posYSpin->setRange(-99999,99999); posYSpin->setDecimals(1); posYSpin->setValue(ctr.y());
    auto *widthSpin  = new QDoubleSpinBox; widthSpin->setRange(0.1,100); widthSpin->setDecimals(3); widthSpin->setSuffix(QStringLiteral(" in")); widthSpin->setValue(node->boundingRect().width()/72.0);
    auto *heightSpin = new QDoubleSpinBox; heightSpin->setRange(0.1,100); heightSpin->setDecimals(3); heightSpin->setSuffix(QStringLiteral(" in")); heightSpin->setValue(node->boundingRect().height()/72.0);
    auto *fixedsizeCb = new QCheckBox; fixedsizeCb->setChecked(node->dotAttr(QStringLiteral("fixedsize")) == QStringLiteral("true"));
    auto *pinCb  = new QCheckBox; pinCb->setChecked(node->dotAttr(QStringLiteral("pin")) == QStringLiteral("true"));
    auto *orientSpin = new QDoubleSpinBox; orientSpin->setRange(-360,360); orientSpin->setDecimals(1);
    orientSpin->setValue(node->dotAttr(QStringLiteral("orientation")).toDouble());
    auto *marginEdit = new QLineEdit(node->dotAttr(QStringLiteral("margin")));
    auto *skewSpin  = new QDoubleSpinBox; skewSpin->setRange(-100,100); skewSpin->setDecimals(2);
    skewSpin->setValue(node->dotAttr(QStringLiteral("skew")).toDouble());
    auto *distSpin  = new QDoubleSpinBox; distSpin->setRange(-100,100); distSpin->setDecimals(2);
    distSpin->setValue(node->dotAttr(QStringLiteral("distortion")).toDouble());

    geoForm->addRow(tr("Position X (scene):"), posXSpin);
    geoForm->addRow(tr("Position Y (scene):"), posYSpin);
    geoForm->addRow(tr("Width:"),   widthSpin);
    geoForm->addRow(tr("Height:"),  heightSpin);
    geoForm->addRow(tr("Fixed size:"),  fixedsizeCb);
    geoForm->addRow(tr("Pin:"),         pinCb);
    geoForm->addRow(tr("Orientation:"), orientSpin);
    geoForm->addRow(tr("Margin:"),      marginEdit);
    geoForm->addRow(tr("Skew:"),        skewSpin);
    geoForm->addRow(tr("Distortion:"),  distSpin);

    // ── Tab 3: Links / Meta ──
    auto *metaTab  = new QWidget;
    auto *metaForm = new QFormLayout(metaTab);

    auto *tooltipEdit = new QLineEdit(node->dotAttr(QStringLiteral("tooltip")));
    auto *urlEdit     = new QLineEdit(node->dotAttr(QStringLiteral("URL")));
    auto *targetEdit  = new QLineEdit(node->dotAttr(QStringLiteral("target")));
    auto *commentEdit = new QLineEdit(node->dotAttr(QStringLiteral("comment")));
    auto *groupEdit   = new QLineEdit(node->dotAttr(QStringLiteral("group")));
    auto *layerEdit   = new QLineEdit(node->dotAttr(QStringLiteral("layer")));

    metaForm->addRow(tr("Tooltip:"), tooltipEdit);
    metaForm->addRow(tr("URL:"),     urlEdit);
    metaForm->addRow(tr("Target:"),  targetEdit);
    metaForm->addRow(tr("Comment:"), commentEdit);
    metaForm->addRow(tr("Group:"),   groupEdit);
    metaForm->addRow(tr("Layer:"),   layerEdit);

    tabs->addTab(appTab,  tr("Appearance"));
    tabs->addTab(geoTab,  tr("Geometry"));
    tabs->addTab(metaTab, tr("Links / Meta"));

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    mainLayout->addWidget(tabs);
    mainLayout->addWidget(btns);
    QTimer::singleShot(0, labelEdit, [labelEdit]() { labelEdit->setFocus(); labelEdit->end(false); });

    if (dlg.exec() != QDialog::Accepted) return;
    const NodeSnapshot before = snapshotNode(node);

    // Apply appearance
    node->setLabel    (labelEdit->text());
    node->setNodeShape(shapeCombo->currentText());
    node->setFillcolor(newFill);
    node->setBordercolor(newBorder);
    node->setFontcolor(newFont);
    node->setFontname (fontnameEdit->text());
    node->setFontsize (fontsizeSpin->value());
    {
        QStringList flags;
        if (filledCb->isChecked())    flags << QStringLiteral("filled");
        if (dashedCb->isChecked())    flags << QStringLiteral("dashed");
        if (dottedCb->isChecked())    flags << QStringLiteral("dotted");
        if (boldCb->isChecked())      flags << QStringLiteral("bold");
        if (roundedCb->isChecked())   flags << QStringLiteral("rounded");
        if (diagonalsCb->isChecked()) flags << QStringLiteral("diagonals");
        node->setNodeStyle(flags.join(u','));
    }
    node->setPeripheries(peripheriesSpin->value());

    // Apply geometry
    const qreal newW = widthSpin->value()  * 72.0;
    const qreal newH = heightSpin->value() * 72.0;
    if (qAbs(newW - node->boundingRect().width()) > 0.5 ||
        qAbs(newH - node->boundingRect().height()) > 0.5) {
        node->setSize(newW, newH);
    }
    const QPointF newCtr(posXSpin->value(), posYSpin->value());
    node->setPos(newCtr - node->boundingRect().center());
    for (EdgeItem *e : std::as_const(node->edges())) e->updatePos();

    // Apply passthrough attrs
    auto setDA = [node](const QString &k, const QString &v) {
        if (v.isEmpty()) node->setDotAttr(k, QString());
        else             node->setDotAttr(k, v);
    };
    setDA(QStringLiteral("fixedsize"),  fixedsizeCb->isChecked()  ? QStringLiteral("true") : QString());
    setDA(QStringLiteral("pin"),        pinCb->isChecked()         ? QStringLiteral("true") : QString());
    setDA(QStringLiteral("orientation"),orientSpin->value() != 0.0 ? QString::number(orientSpin->value(),'f',1) : QString());
    setDA(QStringLiteral("margin"),     marginEdit->text());
    setDA(QStringLiteral("skew"),       skewSpin->value()  != 0.0  ? QString::number(skewSpin->value(),'f',2)  : QString());
    setDA(QStringLiteral("distortion"), distSpin->value()  != 0.0  ? QString::number(distSpin->value(),'f',2)  : QString());
    setDA(QStringLiteral("tooltip"),    tooltipEdit->text());
    setDA(QStringLiteral("URL"),        urlEdit->text());
    setDA(QStringLiteral("target"),     targetEdit->text());
    setDA(QStringLiteral("comment"),    commentEdit->text());
    setDA(QStringLiteral("group"),      groupEdit->text());
    setDA(QStringLiteral("layer"),      layerEdit->text());

    pushUndoCommand(new NodePropertyCommand(this, before, snapshotNode(node)));
    flushWriteBack();
}

void GraphCanvas::editEdgeProperties(EdgeItem *edge) {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Edge Properties"));
    auto *form = new QFormLayout(&dlg);

    auto *labelEdit = new QLineEdit(edge->edgeLabel());

    QString newColor = edge->edgeColor();
    auto *colorW = makeColorWidget(edge->edgeColor(), &dlg,
                                    [&newColor](const QString &c) { newColor = c; });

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
    weightSpin->setRange(0.0, 1000.0); weightSpin->setDecimals(1); weightSpin->setValue(edge->edgeWeight());
    auto *constraintCheck = new QCheckBox; constraintCheck->setChecked(edge->constraint());

    form->addRow(tr("Label:"),           labelEdit);
    form->addRow(tr("Color:"),           colorW);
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
    QTimer::singleShot(0, labelEdit, [labelEdit]() { labelEdit->setFocus(); labelEdit->end(false); });
    if (dlg.exec() != QDialog::Accepted) return;
    const EdgeSnapshot before = snapshotEdge(edge);

    // Handle label item creation/removal
    const QString newLabel = labelEdit->text();
    edge->setEdgeLabel(newLabel);
    if (!newLabel.isEmpty() && !edge->labelItem()) {
        auto *lbl = new EdgeLabelItem(newLabel, edge, this);
        lbl->syncToMidpoint();
        m_scene->addItem(lbl);
        edge->setLabelItem(lbl);
    } else if (newLabel.isEmpty() && edge->labelItem()) {
        m_scene->removeItem(edge->labelItem());
        delete edge->labelItem();
        edge->setLabelItem(nullptr);
    }

    edge->setEdgeColor   (newColor.isEmpty() ? QStringLiteral("black") : newColor);
    edge->setEdgePenwidth(penwidthSpin->value());
    edge->setEdgeStyle   (styleCombo->currentText());
    edge->setArrowhead   (arrowheadCombo->currentText());
    edge->setArrowdir    (dirCombo->currentText());
    edge->setEdgeWeight  (weightSpin->value());
    edge->setConstraint  (constraintCheck->isChecked());
    pushUndoCommand(new EdgePropertyCommand(this, before, snapshotEdge(edge)));
    flushWriteBack();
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

#include "graphcanvas.moc"
