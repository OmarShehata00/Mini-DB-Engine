#include <filesystem> // std::filesystem::remove_all: wipes the old test folder
#include <iostream>   // std::cout: prints what the test is doing
#include <string>
#include <vector>

#include "disk_io/disk_io.hpp"

// =============================================
// Test settings
// =============================================

// Folder and file used by this test. The file name must match
// DATABASE_FILE_NAME in disk_manager.cpp.
const std::string DATA_FOLDER = "smoke_test_data";
const std::string DATABASE_FILE = DATA_FOLDER + "/database.GO10";

// Counts how many checks failed so main can report a final result.
int failedChecks = 0;

// =============================================
// Small helper functions
// =============================================

// Prints one check result and counts failures.
void check(bool conditionIsTrue, const std::string &description) {
  if (conditionIsTrue) {
    std::cout << "  [PASS] " << description << "\n";
  } else {
    std::cout << "  [FAIL] " << description << "\n";
    failedChecks++;
  }
}

// Converts one cell to text so it can be printed.
std::string cellText(const TableCell &cell) {
  if (cell.type == DataType::INT) {
    return std::to_string(cell.intValue);
  }
  if (cell.type == DataType::FLOAT) {
    return std::to_string(cell.floatValue);
  }
  return cell.textValue;
}

// Prints the first `maxRowsToShow` rows of a table, one row per line.
void printTable(const Table &table, size_t maxRowsToShow) {
  std::cout << "  Table '" << table.name << "' has " << table.rows.size()
            << " rows:\n";
  for (size_t rowIndex = 0;
       rowIndex < table.rows.size() && rowIndex < maxRowsToShow; rowIndex++) {
    std::cout << "    ";
    for (const TableCell &cell : table.rows[rowIndex].cells) {
      // Long text is cut to 12 characters to keep the output readable.
      std::string text = cellText(cell);
      if (text.size() > 12) {
        text = text.substr(0, 12) + "...";
      }
      std::cout << text << " | ";
    }
    std::cout << "\n";
  }
}

// Returns true when two tables have the same rows with the same values.
bool tablesMatch(const Table &first, const Table &second) {
  if (first.rows.size() != second.rows.size()) {
    return false;
  }
  for (size_t rowIndex = 0; rowIndex < first.rows.size(); rowIndex++) {
    const TableRow &firstRow = first.rows[rowIndex];
    const TableRow &secondRow = second.rows[rowIndex];
    if (firstRow.cells.size() != secondRow.cells.size()) {
      return false;
    }
    for (size_t cellIndex = 0; cellIndex < firstRow.cells.size(); cellIndex++) {
      // Comparing the text form is enough here, because type mismatches
      // would also change the printed value or crash the earlier steps.
      if (firstRow.cells[cellIndex].type != secondRow.cells[cellIndex].type ||
          cellText(firstRow.cells[cellIndex]) !=
              cellText(secondRow.cells[cellIndex])) {
        return false;
      }
    }
  }
  return true;
}

// Returns how many pages the database file currently contains.
int pagesInFile() { return FileManager(DATABASE_FILE).pageCount(); }

// Saves the table, loads it back from disk, and checks that the loaded copy
// equals the saved one. This is the normal "save, then read" round trip.
void saveAndVerify(DiskManager &disk, const Table &tableToSave) {
  disk.saveTable(tableToSave);
  Table reloadedTable = disk.loadTable(tableToSave.name);
  check(tablesMatch(tableToSave, reloadedTable),
        "'" + tableToSave.name + "' reloads identical to what was saved (" +
            std::to_string(reloadedTable.rows.size()) + " rows)");
}

// Builds one row for the students table: id, name, score.
TableRow makeStudentRow(int id, const std::string &name, double score) {
  TableRow row;
  row.cells.push_back(TableCell(id));
  row.cells.push_back(TableCell(name));
  row.cells.push_back(TableCell(score));
  return row;
}

// Builds one row for the courses table: code, credits.
TableRow makeCourseRow(const std::string &code, int credits) {
  TableRow row;
  row.cells.push_back(TableCell(code));
  row.cells.push_back(TableCell(credits));
  return row;
}

// =============================================
// The smoke test
// =============================================

void runSmokeTest() {
  // Start from a clean folder so old data cannot affect the result.
  std::filesystem::remove_all(DATA_FOLDER);
  DiskManager disk(DATA_FOLDER);
  std::cout << "Database created. Pages in file: " << pagesInFile() << "\n";

  // ---- Step 1: first table with a few rows ----
  std::cout << "\n[1] Create 'students' and add 3 rows\n";
  disk.createTable("students", {{"id", DataType::INT},
                                {"name", DataType::TEXT},
                                {"score", DataType::FLOAT}});
  check(disk.tableExists("students"), "'students' exists after createTable");

  Table students = disk.loadTable("students");
  students.rows.push_back(makeStudentRow(1, "Ali", 3.5));
  students.rows.push_back(makeStudentRow(2, "Sara", 3.9));
  students.rows.push_back(makeStudentRow(3, "Omar", 2.75));
  saveAndVerify(disk, students);
  printTable(disk.loadTable("students"), 5);

  // ---- Step 2: second table with a few rows ----
  std::cout << "\n[2] Create 'courses' and add 2 rows\n";
  disk.createTable("courses",
                   {{"code", DataType::TEXT}, {"credits", DataType::INT}});
  Table courses = disk.loadTable("courses");
  courses.rows.push_back(makeCourseRow("CS101", 3));
  courses.rows.push_back(makeCourseRow("DB201", 4));
  saveAndVerify(disk, courses);
  printTable(disk.loadTable("courses"), 5);

  // ---- Step 3: keep growing 'students' until it needs more pages ----
  std::cout << "\n[3] Add 50 wide rows to 'students' per batch\n";
  int pagesAtStart = pagesInFile();
  int nextId = 4;
  for (int batchNumber = 1; batchNumber <= 6; batchNumber++) {
    int pagesBeforeBatch = pagesInFile();

    // Normal usage: load the table, change it in memory, save it.
    Table currentStudents = disk.loadTable("students");
    for (int rowCount = 0; rowCount < 50; rowCount++) {
      currentStudents.rows.push_back(
          makeStudentRow(nextId, std::string(100, 'x'), nextId * 0.5));
      nextId++;
    }
    saveAndVerify(disk, currentStudents);

    int pagesAfterBatch = pagesInFile();
    std::cout << "  Batch " << batchNumber << ": pages in file "
              << pagesBeforeBatch << " -> " << pagesAfterBatch;
    if (pagesAfterBatch > pagesBeforeBatch) {
      std::cout << "  (new page allocated)";
    }
    std::cout << "\n";
  }
  check(pagesInFile() > pagesAtStart,
        "The file grew, so saveTable allocated new pages for 'students'");

  // ---- Step 4: the other table must be unaffected ----
  std::cout << "\n[4] Add a row to 'courses' after 'students' grew\n";
  Table coursesAgain = disk.loadTable("courses");
  check(coursesAgain.rows.size() == 2,
        "'courses' still has its 2 original rows");
  coursesAgain.rows.push_back(makeCourseRow("OS301", 3));
  saveAndVerify(disk, coursesAgain);
  check(disk.loadTable("students").rows.size() == 303,
        "'students' still has all 303 rows (3 + 6 batches of 50)");

  // ---- Step 5: data must survive a new DiskManager ----
  std::cout << "\n[5] Open the database again with a new DiskManager\n";
  DiskManager reopenedDisk(DATA_FOLDER);
  check(reopenedDisk.loadTable("students").rows.size() == 303,
        "'students' has 303 rows after reopening");
  check(reopenedDisk.loadTable("courses").rows.size() == 3,
        "'courses' has 3 rows after reopening");
}

// =============================================
// Entry point
// =============================================

int main() {
  try {
    runSmokeTest();
  } catch (const std::exception &error) {
    // Any exception thrown by DiskManager lands here, with its message.
    std::cout << "  [FAIL] Unexpected exception: " << error.what() << "\n";
    failedChecks++;
  }

  std::cout << "\n=============================================\n";
  if (failedChecks == 0) {
    std::cout << "SMOKE TEST PASSED\n";
    return 0;
  }
  std::cout << "SMOKE TEST FAILED (" << failedChecks << " problems)\n";
  return 1;
}
