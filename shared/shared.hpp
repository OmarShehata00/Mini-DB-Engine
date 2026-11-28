#ifndef SHARED_H
#define SHARED_H

#include <string>
#include <vector>

// =============================================
// shared diffinitions
// =============================================

enum class DataType { TEXT, INT, FLOAT };

class TableCell {
public:
  DataType type;
  std::string textValue;
  int intValue;
  double floatValue;

  TableCell() : type(DataType::TEXT), intValue(0), floatValue(0) {}
  TableCell(std::string v)
      : type(DataType::TEXT), textValue(v), intValue(0), floatValue(0) {}
  TableCell(int v) : type(DataType::INT), intValue(v), floatValue(0) {}
  TableCell(double v) : type(DataType::FLOAT), intValue(0), floatValue(v) {}
};

class Column {
public:
  std::string name;
  DataType type;
};

using RowID = unsigned int;

class TableRow {
public:
  RowID id;
  std::vector<TableCell> cells;
};

class Table {
public:
  std::string name;
  std::vector<Column> columns;
  std::vector<TableRow> rows;
  RowID nextRowId = 1;
};

class ResultTable {
public:
  Table table;
};

enum class QueryType { SELECT_QUERY, INSERT_QUERY, UPDATE_QUERY, DELETE_QUERY };

class Assignment {
public:
  std::string columnName;
  TableCell value;
};

class Query {
public:
  QueryType type;

  std::string tableName;
  std::string condition; // Empty means no WHERE clause.

  std::vector<std::string> columns;    // SELECT
  std::vector<TableCell> values;       // INSERT
  std::vector<Assignment> assignments; // UPDATE
};

// disk io team ----------------------

class DiskManager {
public:
  void createTable(const std::vector<Column> schema);
  Table loadTable(const std::string &tableName);
  void saveTable(const Table &table);
};

// parser team -------------------------
class Parser {
public:
  Query parseQuery(const std::string &sql);
};

class ConditionEvaluator {
public:
  std::vector<RowID> evaluateCondition(const Table &table,
                                       const std::string &condition) const;
};

// executor team --------------------------
class Executor {
public:
  ResultTable executeQuery(const Query &query, DiskManager &disk);

private:
  ResultTable select(const Table &table, const std::vector<RowID> &rowIds,
                     const std::vector<std::string> &columns);

  void insert(Table &table, const std::vector<TableCell> &values);

  void update(Table &table, const std::vector<RowID> &rowIds,
              const std::vector<Assignment> &assignments);

  void deleteRows(Table &table, const std::vector<RowID> &rowIds);
};

// ui team -----------------------------------
class UIManager {
public:
  std::string getQueryString();
  void displayTable(const ResultTable &result);
};

#endif
