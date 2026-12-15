#pragma once
#include "model.h"
namespace borelis {
// Input is a local .xlsx file.
// Any structural, numeric or relational error throws a user-facing QString.
Dataset importWorkbook(const QString &file);
using Rows = QMap<int, QStringList>;
struct Sheets : QMap<QString, Rows> {
  bool dates1904 = false;
};
Sheets readWorkbook(const QString &file);
Dataset validateWorkbook(const Sheets &sheets);
} // namespace borelis
