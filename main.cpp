#include <exception>
#include <iostream>
#include <string>
#include <vector>

#include "shared.hpp"

namespace {

// Runs one SQL statement through the full pipeline:
// parse -> execute (which loads/saves via DiskManager and prints via
// UIManager). Every layer reports failures by throwing, so a single try/catch
// here keeps one bad statement from terminating the program and routes the
// message through the UI layer, as the finished application would.
void runStatement(const std::string &sql, const Parser &parser,
                  Executor &executor, DiskManager &disk, UIManager &ui) {
  try {
    Query query = parser.parseQuery(sql);
    executor.executeQuery(query, disk);
  } catch (const std::exception &error) {
    ui.DisplayError(error.what());
  }
}

// Fixed statement sequence covering each supported query type. The order
// matters: the table must exist before rows are inserted, and rows must
// exist before they can be selected, updated, or deleted.
void runDemo(const Parser &parser, Executor &executor, DiskManager &disk,
             UIManager &ui) {
  const std::vector<std::string> script = {
      "CREATE TABLE students (id INT, name TEXT, gpa FLOAT)",
      "INSERT INTO students VALUES (1, 'Ali', 3.5)",
      "INSERT INTO students VALUES (2, 'Sara', 3)", // INT literal into FLOAT
                                                    // column tests coercion
      "INSERT INTO students VALUES (3, 'Omar', 2.8)",
      "SELECT * FROM students",
      "SELECT name, gpa FROM students WHERE gpa >= 3.0",
      "UPDATE students SET gpa = 3.9 WHERE id = 3",
      "SELECT * FROM students WHERE id = 3",
      "DELETE FROM students WHERE id = 1",
      "SELECT * FROM students",
      "SELECT * FROM missing_table", // error path: table does not exist
      "SELECT nope FROM students",   // error path: column does not exist
  };

  for (const std::string &sql : script) {
    // Echo each statement so the output reads as a transcript.
    std::cout << "\n> " << sql << "\n";
    runStatement(sql, parser, executor, disk, ui);
  }
}

} // namespace

int main(int argc, char *argv[]) {
  // One instance of each layer; DiskManager stores its files under "data".
  DiskManager disk("data");
  Parser parser;
  Executor executor;
  UIManager ui;

  // Scripted mode: run the fixed sequence and exit.
  if (argc > 1 && std::string(argv[1]) == "--demo") {
    runDemo(parser, executor, disk, ui);
    return 0;
  }

  // Interactive mode: read-eval-print loop, ended by "exit" or "quit".
  while (true) {
    const std::string sql = ui.getQueryString();
    if (sql == "exit" || sql == "quit")
      break;
    if (sql.empty())
      continue; // ignore blank lines rather than sending them to the parser
    runStatement(sql, parser, executor, disk, ui);
  }
  return 0;
}
