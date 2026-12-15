#pragma once
#include "data.h"
QString iceFolder();
MapData cachedIce(QString folder);
struct IceResult {
  MapData atlas;
  QString status, detail;
};
IceResult fetchIce(QString folder, QDate current);
IceResult iceForDate(QString folder, QDate day, bool allowNetwork = true);
void iceTests();
