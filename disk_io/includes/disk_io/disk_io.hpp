#ifndef DISK_IO_H
#define DISK_IO_H

#include <map>
#include <string>
#include <vector>

#include "shared.hpp"

// Size of every on-disk page in bytes (8 KiB). Single source of truth
// for all disk code.
const int PAGE_SIZE = 8192;

// A fixed-size block of bytes organized as a slotted page.
//
// Layout:
//   [ header | slot 0 | slot 1 | ... free space ... | record 1 | record 0 ]
//
// - Header: number of slots, and the offset where the record area begins.
// - Slot: offset and length of one record.
// - Slots grow forward from the header; records grow backward from the
//   end of the page, so free space is always one contiguous gap.
class Page {
  int recordSIze = 0;
  int numRecord = 0;
  std::vector<char> bytes;

public:
  // Creates an empty page: zero slots, record area starting at PAGE_SIZE.
  Page();

  // Read-only view of the page's raw bytes, used when writing to disk.
  const std::vector<char> &rawBytes() const;

  // Builds a page from exactly PAGE_SIZE bytes read from disk.
  // Throws std::runtime_error if the byte count is wrong.
  static Page fromRawBytes(const std::vector<char> &rawBytes);

  // Number of records currently stored in this page.
  int recordCount() const;

  // True if a record of `recordSize` bytes fits, counting the extra
  // space its slot entry needs.
  bool hasSpaceFor(int recordSize) const;

  // Appends a record and returns true, or returns false if it does not fit.
  bool addRecord(const std::vector<char> &record);

  // Returns the bytes of the record stored in the given slot.
  std::vector<char> readRecord(int slot) const;
};

// Row encoding. Cells are written in column order:
//   INT   -> 4 bytes
//   FLOAT -> 8 bytes
//   TEXT  -> 4-byte length followed by that many characters
// No per-cell type tag is stored; the schema supplies the types on read.
std::vector<char> serializeRow(const TableRow &row);
TableRow deserializeRow(const std::vector<char> &record,
                        const std::vector<Column> &columns);

// In-memory form of page 0: the catalog of all tables in the database.
// The whole catalog must fit in one page, which limits the table count.
class MetaPage {
public:
  // Next unused page number. Starts at 1 because page 0 is this catalog.
  int nextPageNumber = 1;

  // Table name -> numbers of the pages holding that table's rows.
  std::map<std::string, std::vector<int>> tablePages;

  // Table name -> column definitions (names and types).
  std::map<std::string, std::vector<Column>> tableSchemas;

  // Registers a new table with no data pages yet.
  void addTable(const std::string &tableName,
                const std::vector<Column> &schema);

  // Allocates a new page for the table and returns its page number.
  int addPageToTable(const std::string &tableName);

  // Converts the catalog to and from the bytes of page 0.
  Page toPage() const;
  static MetaPage fromPage(const Page &page);
};

// Reads and writes whole pages at fixed offsets in the database file.
class FileManager {
public:
  explicit FileManager(const std::string &path);

  // Number of complete pages currently in the file.
  int pageCount() const;

  // Reads the page at byte offset pageNumber * PAGE_SIZE.
  Page readPage(int pageNumber) const;

  // Writes the page at byte offset pageNumber * PAGE_SIZE.
  void writePage(int pageNumber, const Page &page);

private:
  // The file is always opened with std::ios::binary so that bytes are
  // never translated (text mode would corrupt pages on Windows).
  std::string filePath;
  int numPages;
};

//=====================================================
// shared endpoints in shared.hpp
//=====================================================

// class DiskManager {
// public:
//   // `dataDir` is the folder that holds one file per table.
//   explicit DiskManager(const std::string &dataDir = "data");
//
//   // Reports whether a table file exists, so callers can check before
//   loading. bool tableExists(const std::string &tableName) const;
//
//   // Creates an empty table file with the given name and schema.
//   void createTable(const std::string &tableName,
//                    const std::vector<Column> &schema);
//
//   // Reads a whole table from disk into memory.
//   Table loadTable(const std::string &tableName) const;
//
//   // Writes a whole table back to disk, replacing the previous contents.
//   void saveTable(const Table &table) const;
// };

#endif
