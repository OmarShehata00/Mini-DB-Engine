#include "ui/ui.hpp"

#include <cctype>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

// ========================= Helping Methods =========================

// validates the user's sql input.
static bool validateQuery(const std::string &query) {
  for (char ch : query) {
    if (!std::isspace(static_cast<unsigned char>(ch))) {
      return true;
    }
  }
  return false;
}

// helping method to show the output in a good way.
static void printSeparator(const std::vector<size_t> &widths) {
  std::cout << "+";

  for (size_t width : widths) {
    std::cout << std::string(width + 2, '-') << "+";
  }

  std::cout << "\n";
}

// turn any value into string to display it without problems;
std::string cellToString(const TableCell &cell) {

  switch (cell.type) {

  case DataType::TEXT:
    return cell.textValue;

  case DataType::INT:
    return std::to_string(cell.intValue);

  case DataType::FLOAT:
    return std::to_string(cell.floatValue);

  default:
    return "";
  }

  // ========================= main ui logic =========================

  // getting sql input from user.
  std::string UIManager::getQueryString() {
    std::string query;

    std::cout << "Enter SQL Query: ";
    std::getline(std::cin, query);

    // it will keep asking the user to enter a valid input.
    while (!validateQuery(query)) {
      std::cout << "Query cannot be empty. Try again: ";
      std::getline(std::cin, query);
    }

    return query;
  }

  // diplays an error coming from another layer.
  void UIManager::DisplayError(const std::string &message) {
    std::cout << "Error: " << message << std::endl;
  }

  // shows that the operation was done successfully.
  void UIManager::DisplaySuccessMessage(const std::string &message) {
    std::cout << message << std::endl;
  }

  // displaying data came to ui in the case of SELECT query.
  void UIManager::displayTable(const Table &result) {

    // Check if there are columns to display
    if (result.columns.empty()) {
      std::cout << "No table data to display.\n";
      return;
    }

    // Store the width of each column
    std::vector<size_t> widths;

    // Initialize widths using column names
    for (const Column &column : result.columns) {
      widths.push_back(column.name.length());
    }

    // Calculate the required width for each column
    for (const TableRow &row : result.rows) {

      for (size_t i = 0; i < result.columns.size() && i < row.cells.size();
           i++) {

        std::string value = UicellToString(row.cells[i]);

        if (value.length() > widths[i]) {
          widths[i] = value.length();
        }
      }
    }

    // Print the top border
    printSeparator(widths);

    // Print column names
    std::cout << "|";

    for (size_t i = 0; i < result.columns.size(); i++) {
      // start printing from the left and leave the free space at the right.
      std::cout << " " << std::left << std::setw(widths[i])
                << result.columns[i].name << " |";
    }

    std::cout << "\n";

    // Print separator between header and rows
    printSeparator(widths);

    // Check if there are records
    if (result.rows.empty()) {
      std::cout << "No records found.\n";
    } else {

      // Print table rows
      for (const TableRow &row : result.rows) {

        std::cout << "|";

        for (size_t i = 0; i < result.columns.size(); i++) {

          std::string value = "";

          if (i < row.cells.size()) {
            value = UicellToString(row.cells[i]);
          }

          std::cout << " " << std::left << std::setw(widths[i]) << value
                    << " |";
        }

        std::cout << "\n";
      }
    }

    // Print the bottom border
    printSeparator(widths);
  }
