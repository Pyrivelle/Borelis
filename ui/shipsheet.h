#pragma once
#include "shipdeck.h"
namespace borelis {
// Common painter and original 604-unit coordinate space for both side sheets.
struct Sheet {
  ShipDeck &deck;
  QPainter &p;
  double w;
  SheetPage page;
  QColor accent;
  bool hit(QString key, QRectF box, QString hint = {}) const {
    return deck.hit(p, key, box, hint);
  }
  void button(QString key, QString label, double y, QColor fill = {},
              int half = 0, bool enabled = true, double height = 42) const;
  void kv(QString key, QString value, double y,
          QColor color = art::white) const;
  void tag(QString value, double y, QColor color = {}, double width = 0) const;
  void copy(QString value, double y, QColor color = art::grey) const;
  void end(QString value, double y, QColor color = art::grey, double size = 14,
           double width = 0) const;
  void sep(double y) const;
  void dot(QPointF o, double r, QColor edge, QColor fill = {},
           double stroke = 1.5) const;
};
} // namespace borelis
