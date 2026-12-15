#include <iostream> // std::cin, std::cout, std::cerr: keyboard and screen
#include <string>
#include <vector>

#include "shared.hpp"

// =============================================
// Helper functions (private to this file)
// =============================================

// Returns `text` with spaces added on the right until it is `width`
//
// characters long. Text that is already long enough is returned unchanged.
static std::string padRight(const std::string &text, size_t width) {
  std::string paddedText = text;
  while (paddedText.size() < width) {
    paddedText += ' ';
  }
  return paddedText;
}

// Joins the texts of one row into one printable line, with " | " between
// columns. Every column except the last is padded to its column width, so
// the columns line up and no line ends with trailing spaces.
static std::string makeLine(const std::vector<std::string> &cellTexts,
                            const std::vector<size_t> &columnWidths) {
  std::string line;

  for (size_t columnIndex = 0; columnIndex < cellTexts.size(); columnIndex++) {
    // Put the divider before every column except the first one.
    if (columnIndex > 0) {
      line += " | ";
    }

    bool isLastColumn = (columnIndex + 1 == cellTexts.size());
    if (isLastColumn) {
      line += cellTexts[columnIndex];
    } else {
      line += padRight(cellTexts[columnIndex], columnWidths[columnIndex]);
    }
  }

  return line;
}

// Builds the line of dashes printed between the header and the data rows.
// Each column gets as many dashes as its width, and "-+-" matches the
// position of the " | " dividers above and below it.
static std::string makeSeparatorLine(const std::vector<size_t> &columnWidths) {
  std::string line;

  for (size_t columnIndex = 0; columnIndex < columnWidths.size();
       columnIndex++) {
    if (columnIndex > 0) {
      line += "-+-";
    }
    line += std::string(columnWidths[columnIndex], '-');
  }

  return line;
}

// Returns `text` without the spaces, tabs and '\r' characters at its start.
// Example: "   select *" becomes "select *".
static std::string removeLeadingSpaces(const std::string &text) {
  // Position of the first character that is not a space, tab or '\r'.
  size_t firstRealCharacter = text.find_first_not_of(" \t\r");

  // npos means every character was whitespace (or the text was empty),
  // so nothing is left after removing it.
  if (firstRealCharacter == std::string::npos) {
    return "";
  }

  // Copy the text starting at the first real character through the end.
  return text.substr(firstRealCharacter);
}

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
  };
}

// =============================================
// UIManager implementation
// =============================================

// Prompts the user and returns one SQL statement on a single line.
// A statement can span several lines and ends at the first ';'.
std::string UIManager::getQueryString() {
  // Collects the lines typed so far for the current statement.
  std::string statement;
  std::string line;

  while (true) {
    // The first line gets the main prompt; later lines get the continuation
    // prompt, which shows that the statement is still unfinished.
    if (statement.empty()) {
      std::cout << "QuarkDB> ";
    } else {
      std::cout << ".......> ";
    }
    // Flush so the prompt appears before the program waits for input.
    std::cout << std::flush;

    // getline fails when the input ends (Ctrl-D or a closed pipe).
    // The unfinished statement is discarded and "" signals the end of input.
    if (!std::getline(std::cin, line)) {
      std::cout << "\n";
      return "";
    }

    // remove leading whitespace so the parser sees the statement as it was
    // typed
    line = removeLeadingSpaces(line);

    // Look for the end of the statement on this line.
    size_t semicolonPosition = line.find(';');
    bool statementEndsHere = (semicolonPosition != std::string::npos);
    if (statementEndsHere) {
      // Keep everything up to and including the ';' and drop the rest.
      line = line.substr(0, semicolonPosition + 1);
    }

    // Join lines with one space so the parser receives a single line.
    // Empty lines at the start of a statement add nothing.
    if (!statement.empty() && !line.empty()) {
      statement += " ";
    }
    statement += line;

    if (statementEndsHere) {
      return statement;
    }
  }
}

// Prints a table as aligned columns with a header row and a row count.
void UIManager::displayTable(const Table &result) {
  // Step 1: convert every cell to text once, so the same text is used both
  // for measuring the column widths and for printing.
  std::vector<std::vector<std::string>> rowTexts;
  for (const TableRow &row : result.rows) {
    std::vector<std::string> cellTexts;
    for (const TableCell &cell : row.cells) {
      cellTexts.push_back(cellToString(cell));
    }
    rowTexts.push_back(cellTexts);
  }

  // Step 2: collect the column names for the header line.
  std::vector<std::string> headerTexts;
  for (const Column &column : result.columns) {
    headerTexts.push_back(column.name);
  }

  // Step 3: find each column's width. Start with the width of its name,
  // then widen it whenever a cell in that column has longer text.
  std::vector<size_t> columnWidths;
  for (const std::string &headerText : headerTexts) {
    columnWidths.push_back(headerText.size());
  }
  for (const std::vector<std::string> &cellTexts : rowTexts) {
    for (size_t columnIndex = 0;
         columnIndex < cellTexts.size() && columnIndex < columnWidths.size();
         columnIndex++) {
      if (cellTexts[columnIndex].size() > columnWidths[columnIndex]) {
        columnWidths[columnIndex] = cellTexts[columnIndex].size();
      }
    }
  }

  // Step 4: print the header, the separator, every row, and the row count.
  std::cout << makeLine(headerTexts, columnWidths) << "\n";
  std::cout << makeSeparatorLine(columnWidths) << "\n";
  for (const std::vector<std::string> &cellTexts : rowTexts) {
    std::cout << makeLine(cellTexts, columnWidths) << "\n";
  }
  std::cout << "(" << result.rows.size() << " rows)\n";
}

// Prints an error message. Errors use std::cerr, which can be redirected
// separately from normal output.
void UIManager::DisplayError(const std::string &message) {
  std::cerr << "Error: " << message << "\n";
}

// Prints a message after an operation succeeded.
void UIManager::DisplaySuccessMessage(const std::string &message) {
  std::cout << message << "\n";
}
