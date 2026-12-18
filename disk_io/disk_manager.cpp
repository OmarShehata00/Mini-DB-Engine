#include "disk_io/disk_io.hpp"

#include <filesystem> // std::filesystem::create_directories: makes the data folder
#include <stdexcept> // std::runtime_error: error type thrown on invalid use

// =============================================
// Private helpers (visible only inside this file)
// =============================================
namespace {

// Name of the single file that stores the catalog and every table's pages.
const std::string DATABASE_FILE_NAME = "database.Quark";

// Page 0 always holds the catalog, so its page number is a named constant.
const int CATALOG_PAGE_NUMBER = 0;

// Reads page 0 from the file and converts it into a catalog object.
MetaPage loadCatalog(const FileManager &fileManager) {
  Page catalogPage = fileManager.readPage(CATALOG_PAGE_NUMBER);
  return MetaPage::fromPage(catalogPage);
}

// Converts the catalog object into a page and writes it to page 0.
void saveCatalog(FileManager &fileManager, const MetaPage &catalog) {
  fileManager.writePage(CATALOG_PAGE_NUMBER, catalog.toPage());
}

// Verifies that every row has one cell per column and that each cell's type
// matches its column's type. Rows are stored without type tags, so a
// mismatch here would be read back as garbage later.
void checkRowsMatchSchema(const Table &table,
                          const std::vector<Column> &schema) {
  for (const TableRow &row : table.rows) {
    // The number of cells must equal the number of columns.
    if (row.cells.size() != schema.size()) {
      throw std::runtime_error("A row in table '" + table.name +
                               "' has the wrong number of cells.");
    }
    // Each cell's type must equal the type declared for its column.
    for (size_t columnIndex = 0; columnIndex < schema.size(); columnIndex++) {
      if (row.cells[columnIndex].type != schema[columnIndex].type) {
        throw std::runtime_error("A cell in column '" +
                                 schema[columnIndex].name + "' of table '" +
                                 table.name + "' has the wrong type.");
      }
    }
  }
}

// Packs rows into as few pages as possible. Rows are added to the current
// page until one does not fit; then a new page is started.
std::vector<Page> packRowsIntoPages(const std::vector<TableRow> &rows) {
  std::vector<Page> finishedPages;
  Page currentPage;

  for (const TableRow &row : rows) {
    std::vector<char> encodedRow = serializeRow(row);

    // The current page is full, so store it and start a fresh page.
    if (!currentPage.hasSpaceFor(static_cast<int>(encodedRow.size()))) {
      finishedPages.push_back(currentPage);
      currentPage = Page();
    }

    // If the row does not fit even in an empty page, it can never be stored.
    if (!currentPage.addRecord(encodedRow)) {
      throw std::runtime_error("A row is too large to fit in one page.");
    }
  }

  // Keep the last page only if it holds at least one row.
  if (currentPage.recordCount() > 0) {
    finishedPages.push_back(currentPage);
  }
  return finishedPages;
}

} // namespace

// =============================================
// DiskManager implementation
// =============================================

// Creates the data folder and database file if they do not exist yet.
DiskManager::DiskManager(const std::string &dataDir) {
  // Make the folder (does nothing if it already exists).
  std::filesystem::create_directories(dataDir);

  // Remember where the database file lives for all later calls.
  databaseFilePath = dataDir + "/" + DATABASE_FILE_NAME;

  // FileManager creates the file if it is missing.
  FileManager fileManager(databaseFilePath);

  // A brand-new file has no pages, so write an empty catalog as page 0.
  if (fileManager.pageCount() == 0) {
    saveCatalog(fileManager, MetaPage());
  }
}

// A table exists exactly when the catalog has a schema for its name.
bool DiskManager::tableExists(const std::string &tableName) const {
  FileManager fileManager(databaseFilePath);
  MetaPage catalog = loadCatalog(fileManager);
  return catalog.tableSchemas.count(tableName) > 0;
}

// Registers a new table in the catalog. No data pages are allocated until
// the first rows are saved.
void DiskManager::createTable(const std::string &tableName,
                              const std::vector<Column> &schema) {
  FileManager fileManager(databaseFilePath);
  MetaPage catalog = loadCatalog(fileManager);

  // Refuse duplicate names so an existing table is never overwritten.
  if (catalog.tableSchemas.count(tableName) > 0) {
    throw std::runtime_error("Table already exists: " + tableName);
  }

  catalog.addTable(tableName, schema);
  saveCatalog(fileManager, catalog);
}

// Reads every row of a table from its pages into memory.
Table DiskManager::loadTable(const std::string &tableName) const {
  FileManager fileManager(databaseFilePath);
  MetaPage catalog = loadCatalog(fileManager);

  if (catalog.tableSchemas.count(tableName) == 0) {
    throw std::runtime_error("Table does not exist: " + tableName);
  }

  // Start the result with the table's name and schema from the catalog.
  Table table;
  table.name = tableName;
  table.columns = catalog.tableSchemas[tableName];

  // Visit each page that belongs to this table.
  for (int pageNumber : catalog.tablePages[tableName]) {
    Page page = fileManager.readPage(pageNumber);

    // Decode every record (slot) in the page into a row.
    for (int slotIndex = 0; slotIndex < page.recordCount(); slotIndex++) {
      std::vector<char> encodedRow = page.readRecord(slotIndex);
      table.rows.push_back(deserializeRow(encodedRow, table.columns));
    }
  }

  return table;
}

// Replaces the stored rows of a table with the rows in `table`.
void DiskManager::saveTable(const Table &table) const {
  FileManager fileManager(databaseFilePath);
  MetaPage catalog = loadCatalog(fileManager);

  if (catalog.tableSchemas.count(table.name) == 0) {
    throw std::runtime_error("Table does not exist: " + table.name);
  }

  // The catalog's schema is the source of truth; validate rows against it.
  checkRowsMatchSchema(table, catalog.tableSchemas[table.name]);

  // Build the new page contents in memory before touching the file.
  std::vector<Page> newPages = packRowsIntoPages(table.rows);

  // Allocate extra pages if the table now needs more than it owns.
  while (catalog.tablePages[table.name].size() < newPages.size()) {
    catalog.addPageToTable(table.name);
  }

  // Overwrite every page the table owns. Pages beyond the new content are
  // written empty, so deleted rows disappear and the page stays reusable.
  const std::vector<int> &ownedPageNumbers = catalog.tablePages[table.name];
  for (size_t pageIndex = 0; pageIndex < ownedPageNumbers.size(); pageIndex++) {
    if (pageIndex < newPages.size()) {
      fileManager.writePage(ownedPageNumbers[pageIndex], newPages[pageIndex]);
    } else {
      fileManager.writePage(ownedPageNumbers[pageIndex], Page());
    }
  }

  // Save the catalog last, since it may now list newly allocated pages.
  saveCatalog(fileManager, catalog);
}
