#include <stdexcept>

#include "shared.hpp"

bool Executor::rowMatches(const Table &table, const TableRow &row,
                          const Condition &condition) {
  if (!condition.present)
    return true;

  Utils util;
  int columnIndex = -1;
  bool isFound = false;
  for (int i = 0; i < table.columns.size(); i++) {
    if (table.columns[i].name == condition.columnName) {
      columnIndex = i;
      break;
    }
  }
  if (columnIndex == -1) {
    throw std::runtime_error("Column didn't exist\n");
  }
  const TableCell &cell = row.cells[columnIndex];

  // INT and FLOAT are both numeric and compareCells handles them together,
  // so only a TEXT-versus-numeric pairing counts as a type mismatch.
  const bool cellIsText = cell.type == DataType::TEXT;
  const bool valueIsText = condition.value.type == DataType::TEXT;
  if (cellIsText != valueIsText) {
    throw std::runtime_error("Type Mismatch\n");
  }

  int comResult = util.compareCells(row.cells[columnIndex], condition.value);
  switch (condition.op) {
  case CompareOp::EQ:
    return comResult == 0;
  case CompareOp::NE:
    return comResult != 0;
  case CompareOp::GT:
    return comResult > 0;
  case CompareOp::GE:
    return comResult >= 0;
  case CompareOp::LE:
    return comResult <= 0;
  case CompareOp::LT:
    return comResult < 0;
  }
  throw std::runtime_error("Un_Defined Operator");
}

void addRow(Table &table, const std::vector<TableCell> &cells) {
  // Cell order must match Table::columns, so the counts must be equal.
  if (cells.size() != table.columns.size()) {
    throw std::invalid_argument(
        "addRow: cell count does not match column count");
  }

  // Wrap the cells in a TableRow and append it to the table.
  TableRow row;
  row.cells = cells;
  table.rows.push_back(row);
}

Table Executor::select(const Table &table, const Condition &condition,
                       const std::vector<std::string> &columns) {
  Table result;
  result.name = table.name;

  // Step 1: decide which table columns to keep (by index).
  std::vector<size_t> keepIndexes;

  if (columns.empty()) {
    // Empty list means "*": keep every column.
    for (size_t i = 0; i < table.columns.size(); i++)
      keepIndexes.push_back(i);
  } else {
    // Keep the columns in the order the query asked for them.
    for (const std::string &wanted : columns) {
      bool found = false;
      for (size_t i = 0; i < table.columns.size(); i++) {
        if (table.columns[i].name == wanted) {
          keepIndexes.push_back(i);
          found = true;
          break;
        }
      }
      if (!found)
        throw std::runtime_error("Column doesn't exist: " + wanted);
    }
  }

  // Step 2: build the result schema from those columns.
  for (size_t idx : keepIndexes)
    result.columns.push_back(table.columns[idx]);

  // Step 3: keep matching rows, copying only the selected cells.
  for (const TableRow &row : table.rows) {
    if (!rowMatches(table, row, condition))
      continue;

    TableRow outRow;
    for (size_t idx : keepIndexes)
      outRow.cells.push_back(row.cells[idx]);

    result.rows.push_back(outRow);
  }

  return result;
}
