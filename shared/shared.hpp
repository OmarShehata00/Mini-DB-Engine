#ifndef SHARED_H
#define SHARED_H

#include <string>
#include <vector>

// =============================================
// Shared definitions
// =============================================

// Value types supported by the engine. NULL is intentionally unsupported.
enum class DataType { TEXT, INT, FLOAT };

// One value in a row. Only the field matching `type` is meaningful;
// the others stay at their defaults. Three fields trade a little memory
// for code that needs no unions or variants.
struct TableCell {
  DataType type = DataType::TEXT;
  std::string textValue;
  int intValue = 0;
  double floatValue = 0.0;

  // Default constructor: an empty TEXT cell.
  TableCell() = default;
  // Typed constructors set the matching field and tag the type.
  TableCell(const std::string &v) : type(DataType::TEXT), textValue(v) {}
  TableCell(int v) : type(DataType::INT), intValue(v) {}
  TableCell(double v) : type(DataType::FLOAT), floatValue(v) {}
};

class Utils {
public:
  // Converts a cell to display/storage text. Implemented once in shared.cpp
  // so the UI and disk layers format values identically.
  std::string cellToString(const TableCell &cell);

  // Three-way comparison: negative if a < b, zero if equal, positive if a > b.
  // INT and FLOAT are compared numerically; TEXT is compared lexicographically.
  // When one side is TEXT and the other numeric, both are compared as text
  // (via cellToString), so the result is always defined.
  int compareCells(const TableCell &a, const TableCell &b);
};
// Schema entry describing one column.
struct Column {
  std::string name;
  DataType type = DataType::TEXT;
};

// One row. Cell order matches Table::columns order.
struct TableRow {
  std::vector<TableCell> cells;
};

// An in-memory table: schema plus all rows. Also used as the query result,
// in which case `columns` holds only the selected columns.
struct Table {
  std::string name;
  std::vector<Column> columns;
  std::vector<TableRow> rows;
};

// Comparison operators allowed in a WHERE clause.
enum class CompareOp { EQ, NE, LT, LE, GT, GE };

// A single "column <op> value" comparison. When `present` is false the
// query has no WHERE clause and every row matches.
struct Condition {
  bool present = false;
  std::string columnName;
  CompareOp op = CompareOp::EQ;
  TableCell value;
};

// Statement kinds the engine supports.
enum class QueryType {
  CREATE_QUERY,
  SELECT_QUERY,
  INSERT_QUERY,
  UPDATE_QUERY,
  DELETE_QUERY
};

// One column = value pair from an UPDATE ... SET clause.
struct Assignment {
  std::string columnName;
  TableCell value;
};

// Parser output / executor input. Only the fields relevant to `type` are used.
struct Query {
  QueryType type = QueryType::SELECT_QUERY;
  std::string tableName;
  Condition condition;                 // SELECT, UPDATE, DELETE
  std::vector<std::string> columns;    // SELECT; empty means "*"
  std::vector<TableCell> values;       // INSERT; positional, all columns
  std::vector<Assignment> assignments; // UPDATE
  std::vector<Column> schema;          // CREATE
};

// ---------------- Disk IO team ----------------
// Persists whole tables. Each query loads the table, works on the
// in-memory copy, and saves it back only if the query modified it.
class DiskManager {
public:
  // `dataDir` is the folder that holds one file per table.
  explicit DiskManager(const std::string &dataDir = "data");

  // Reports whether a table file exists, so callers can check before loading.
  bool tableExists(const std::string &tableName) const;

  // Creates an empty table file with the given name and schema.
  void createTable(const std::string &tableName,
                   const std::vector<Column> &schema);

  // Reads a whole table from disk into memory.
  Table loadTable(const std::string &tableName) const;

  // Writes a whole table back to disk, replacing the previous contents.
  void saveTable(const Table &table) const;

private:
  // Full path of the single database file, e.g. "data/database.db".
  std::string databaseFilePath;
};

// ---------------- Parser team ----------------
class Parser {
public:
  // Converts one SQL statement into a Query.
  // String literals are single-quoted; numeric literals become INT or
  // FLOAT depending on whether they contain a decimal point.
  Query parseQuery(const std::string &sql) const;
};

// ---------------- Executor team ----------------

class Executor {
public:
  // Returns true if the row satisfies the condition. A condition with
  // present == false matches every row.
  bool rowMatches(const Table &table, const TableRow &row,
                  const Condition &condition);
  // Dispatches on query.type. Loads the table via `disk`, applies the query,
  // and saves it back for INSERT, UPDATE, and DELETE. Non-SELECT queries
  // return an empty Table. Coerces INT literals into FLOAT columns
  // where needed.
  Table executeQuery(const Query &query, DiskManager &disk);

private:
  // Returns the rows matching `condition`, keeping only `columns`
  // (all columns when the list is empty).
  Table select(const Table &table, const Condition &condition,
               const std::vector<std::string> &columns);
  // Appends one row built from positional `values`.
  void insert(Table &table, const std::vector<TableCell> &values);
  // Applies `assignments` to every row matching `condition`.
  void update(Table &table, const Condition &condition,
              const std::vector<Assignment> &assignments);
  // Removes every row matching `condition`.
  void deleteRows(Table &table, const Condition &condition);
};

// ---------------- UI team ----------------
class UIManager {
public:
  // Prompts the user and returns one line of SQL input.
  std::string getQueryString();

  // Prints a table with a header row. Uses cellToString for values.
  void displayTable(const Table &result);

  // Prints the error in case the is a error.
  void DisplayError(const std::string &message);

  // Prints a message after a successfull operation.
  void DisplaySuccessMessage(const std::string &message);
};

#endif
