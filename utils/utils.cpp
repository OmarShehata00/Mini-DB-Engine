#include "shared.hpp"

namespace {

// Returns true for the two numeric cell types.
bool isNumeric(const TableCell &cell) {
  return cell.type == DataType::INT || cell.type == DataType::FLOAT;
}

// Widens a numeric cell to double so INT and FLOAT share one comparison path.
// Callers must ensure the cell is numeric.
double toDouble(const TableCell &cell) {
  return cell.type == DataType::INT ? static_cast<double>(cell.intValue)
                                    : cell.floatValue;
}

} // namespace
std::string Utils::cellToString(const TableCell &cell) {

  switch (cell.type) {

  case DataType::TEXT:
    return cell.textValue;

  case DataType::INT:
    return std::to_string(cell.intValue);

  case DataType::FLOAT:
    return std::to_string(cell.floatValue);

  default:
    return "";
  };
}

int Utils::compareCells(const TableCell &a, const TableCell &b) {
  // Both numeric: compare by value. The expression evaluates to -1, 0, or 1
  // because each relational operator yields 0 or 1.
  if (isNumeric(a) && isNumeric(b)) {
    const double x = toDouble(a);
    const double y = toDouble(b);
    return (x > y) - (x < y);
  }

  // Any pairing involving TEXT: compare the string forms lexicographically.
  // std::string::compare returns a negative, zero, or positive value.
  return cellToString(a).compare(cellToString(b));
}
