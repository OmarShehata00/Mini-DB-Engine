#include <exception>
#include <iostream>
#include <string>

#include "shared.hpp"

int main() {
  // Initialize the database components.
  DiskManager disk("data");
  Parser parser;
  Executor executor;
  UIManager ui;

  // Main program loop.
  while (true) {

    // 1. Get SQL input from the user.
    std::string sql = ui.getQueryString();

    // 2. Handle empty input.
    if (sql.empty()) {
      continue;
    }

    // 3. Handle exit commands.
    if (sql == "exit" || sql == "quit") {
      std::cout << "Exiting database engine...\n";
      break;
    }

    // 4. Parse and execute the query.
    try {
      Query query = parser.parseQuery(sql);

      executor.executeQuery(query, disk);

    } catch (const std::exception &error) {

      // Report errors without terminating the program.
      ui.DisplayError(error.what());
    }
  }

  return 0;
}
