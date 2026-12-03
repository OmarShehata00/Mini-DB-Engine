#include "disk_io/disk_io.hpp"

#include <cstring> // std::memcpy: copies raw bytes between memory locations
#include <stdexcept> // std::out_of_range, std::runtime_error: error types thrown on bad input

// =============================================
// Small helper functions for reading/writing ints
// inside the raw `char` byte array safely.
// =============================================

// An anonymous namespace makes everything inside it private to this file.
// Other source files cannot call these helpers or collide with their names.
namespace {

// Page layout (the page is one fixed-size block of bytes):
//
//   [ header ][ slot 0 ][ slot 1 ] ... free space ... [ record 1 ][ record 0 ]
//   ^ byte 0                                           ^ records grow backward
//   from the end
//
// The header holds two ints: slotCount (how many records exist)
// and recordAreaStart (the byte position where the newest record begins).
// Each slot entry holds two ints: recordOffset and recordLength.

// Size of the page header in bytes: two ints (slotCount and recordAreaStart).
const int PAGE_HEADER_SIZE = static_cast<int>(sizeof(int)) * 2;

// Size of one slot entry in bytes: two ints (recordOffset and recordLength).
const int SLOT_ENTRY_SIZE = static_cast<int>(sizeof(int)) * 2;

// Reads a 4-byte int from `pageBytes`, starting at byte position
// `bytePosition`.
int readInt(const std::vector<char> &pageBytes, int bytePosition) {
  int value = 0;
  // memcpy copies the 4 raw bytes into `value`. It is safe even when the
  // position is not aligned to a 4-byte boundary, unlike casting to int*.
  std::memcpy(&value, pageBytes.data() + bytePosition, sizeof(int));
  return value;
}

// Writes the 4-byte int `value` into `pageBytes` at byte position
// `bytePosition`.
void writeInt(std::vector<char> &pageBytes, int bytePosition, int value) {
  // Copies the raw bytes of `value` into the vector's memory. The vector must
  // already be large enough, because this overwrites rather than grows it.
  std::memcpy(pageBytes.data() + bytePosition, &value, sizeof(int));
}

// Appends a 4-byte int to the end of a growing byte buffer `outputBuffer`.
void appendInt(std::vector<char> &outputBuffer, int value) {
  // View the int's memory as individual bytes so they can be copied as a range.
  const char *valueBytes = reinterpret_cast<const char *>(&value);
  // Insert those 4 bytes at the end; the vector grows automatically.
  outputBuffer.insert(outputBuffer.end(), valueBytes, valueBytes + sizeof(int));
}

// Reads a 4-byte int from `inputBuffer` at `readOffset`, then moves
// `readOffset` forward by 4 so the next read continues where this one ended.
int consumeInt(const std::vector<char> &inputBuffer, size_t &readOffset) {
  // Bounds check: reject reads that would run past the end of the buffer,
  // which happens when the stored data is truncated or corrupt.
  if (readOffset + sizeof(int) > inputBuffer.size()) {
    throw std::runtime_error("Corrupt catalog data while reading int.");
  }
  int value = 0;
  // Copy the 4 bytes at the current position into `value`.
  std::memcpy(&value, inputBuffer.data() + readOffset, sizeof(int));
  // Advance the cursor. `readOffset` is a reference, so the caller sees the
  // change.
  readOffset += sizeof(int);
  return value;
}

// Appends a std::string as [4-byte length][characters].
void appendString(std::vector<char> &outputBuffer, const std::string &text) {
  // Write the length first so a reader knows how many characters follow.
  appendInt(outputBuffer, static_cast<int>(text.size()));
  // Write the characters themselves (no null terminator is needed).
  outputBuffer.insert(outputBuffer.end(), text.begin(), text.end());
}

// Reads a [4-byte length][characters] string from `inputBuffer`,
// advancing `readOffset` past everything that was read.
std::string consumeString(const std::vector<char> &inputBuffer,
                          size_t &readOffset) {
  // Read the length prefix; this also advances `readOffset` past those 4 bytes.
  int stringLength = consumeInt(inputBuffer, readOffset);
  // Validate before copying: a negative length or a length larger than the
  // remaining bytes means the data is corrupt.
  if (stringLength < 0 ||
      readOffset + static_cast<size_t>(stringLength) > inputBuffer.size()) {
    throw std::runtime_error("Corrupt catalog data while reading string.");
  }
  // Build the string from exactly `stringLength` bytes starting at the cursor.
  std::string text(inputBuffer.data() + readOffset,
                   inputBuffer.data() + readOffset + stringLength);
  // Move the cursor past the characters just read.
  readOffset += static_cast<size_t>(stringLength);
  return text;
}

// Appends an 8-byte double to the end of a growing byte buffer.
void appendDouble(std::vector<char> &outputBuffer, double value) {
  // View the double's memory as individual bytes so they can be copied
  // as a range into the buffer.
  const char *valueBytes = reinterpret_cast<const char *>(&value);
  // Insert those 8 bytes at the end; the vector grows automatically.
  outputBuffer.insert(outputBuffer.end(), valueBytes,
                      valueBytes + sizeof(double));
}

// Reads an 8-byte double from `inputBuffer` at `readOffset`, then moves
// `readOffset` forward by 8 so the next read continues where this one ended.
double consumeDouble(const std::vector<char> &inputBuffer, size_t &readOffset) {
  // Bounds check: reject reads that would run past the end of the buffer,
  // which happens when the stored record is truncated or corrupt.
  if (readOffset + sizeof(double) > inputBuffer.size()) {
    throw std::runtime_error("Corrupt row data while reading float.");
  }
  double value = 0.0;
  // Copy the 8 bytes at the current position into `value`.
  std::memcpy(&value, inputBuffer.data() + readOffset, sizeof(double));
  // Advance the cursor past the bytes just read.
  readOffset += sizeof(double);
  return value;
}

} // namespace

// =============================================
// Page implementation (slotted page)
// =============================================

// Constructor: creates an empty page of PAGE_SIZE bytes, all set to zero.
Page::Page() : bytes(PAGE_SIZE, 0) {
  // Header field 1 (bytes 0-3): slotCount starts at 0 because no records exist.
  writeInt(bytes, 0, 0);
  // Header field 2 (bytes 4-7): recordAreaStart begins at the very end of the
  // page, since records are stored backward from the end.
  writeInt(bytes, static_cast<int>(sizeof(int)), PAGE_SIZE);
}

// Returns a read-only reference to the page's underlying bytes.
// A reference avoids copying 8 KiB every time a page is written.
const std::vector<char> &Page::rawBytes() const { return bytes; }

// Creates a page whose contents are exactly the given bytes.
Page Page::fromRawBytes(const std::vector<char> &rawBytes) {
  // A page is always exactly PAGE_SIZE bytes. Any other size means the
  // data was truncated or corrupt, so reject it.
  if (static_cast<int>(rawBytes.size()) != PAGE_SIZE) {
    throw std::runtime_error("Raw page data has the wrong size.");
  }
  // Start from an empty page, then replace its bytes with the loaded ones.
  // The header and slots inside the bytes describe the records.
  Page loadedPage;
  loadedPage.bytes = rawBytes;
  return loadedPage;
}

// Returns how many records are stored in this page.
int Page::recordCount() const {
  // The first 4 bytes of the page hold the slot count, which equals the
  // number of records.
  return readInt(bytes, 0);
}

// Checks whether a record of `recordSizeInBytes` (plus its slot entry) fits.
bool Page::hasSpaceFor(int recordSizeInBytes) const {
  // A negative size makes no sense, so report "no space".
  if (recordSizeInBytes < 0) {
    return false;
  }

  // Load the two header values describing the current page state.
  int slotCount = readInt(bytes, 0);
  int recordAreaStart = readInt(bytes, static_cast<int>(sizeof(int)));

  // The slot table starts right after the header and grows forward.
  // Records occupy the bytes from recordAreaStart to the end of the page.
  int slotTableEnd = PAGE_HEADER_SIZE + slotCount * SLOT_ENTRY_SIZE;

  // Free space is the gap between the end of the slot table and the start
  // of the record area.
  int freeSpaceInBytes = recordAreaStart - slotTableEnd;

  // A new record consumes space twice: its own bytes and one new slot entry.
  int requiredSpaceInBytes = recordSizeInBytes + SLOT_ENTRY_SIZE;
  return freeSpaceInBytes >= requiredSpaceInBytes;
}

// Adds a record to the page. Returns true on success, false if it does not fit.
bool Page::addRecord(const std::vector<char> &record) {
  int recordLength = static_cast<int>(record.size());

  // Refuse the insert if the record plus its slot entry cannot fit.
  if (!hasSpaceFor(recordLength)) {
    return false;
  }

  // Load the current header values.
  int slotCount = readInt(bytes, 0);
  int recordAreaStart = readInt(bytes, static_cast<int>(sizeof(int)));

  // Records grow backward, so the new record starts `recordLength` bytes
  // before the current start of the record area.
  int newRecordAreaStart = recordAreaStart - recordLength;

  // Copy the record's bytes into the page at that position.
  // An empty record has nothing to copy, so it is skipped.
  if (recordLength > 0) {
    std::memcpy(bytes.data() + newRecordAreaStart, record.data(),
                static_cast<size_t>(recordLength));
  }

  // The new slot entry goes at the end of the existing slot table.
  int slotPosition = PAGE_HEADER_SIZE + slotCount * SLOT_ENTRY_SIZE;
  // Slot field 1: where the record starts in the page.
  writeInt(bytes, slotPosition, newRecordAreaStart);
  // Slot field 2: how many bytes the record occupies.
  writeInt(bytes, slotPosition + static_cast<int>(sizeof(int)), recordLength);

  // Update the page header: one more slot, and the record area now starts
  // earlier.
  writeInt(bytes, 0, slotCount + 1);
  writeInt(bytes, static_cast<int>(sizeof(int)), newRecordAreaStart);

  // Keep the class's member variables in sync with the page contents.
  numRecord = slotCount + 1;
  recordSIze = recordLength;

  return true;
}

// Returns a copy of the record stored at `slotIndex` (0 is the first record).
std::vector<char> Page::readRecord(int slotIndex) const {
  int slotCount = readInt(bytes, 0);

  // Reject indexes outside the range of existing slots.
  if (slotIndex < 0 || slotIndex >= slotCount) {
    throw std::out_of_range("Page slot index out of range.");
  }

  // Find this slot's entry in the slot table, then read where the record
  // starts and how long it is.
  int slotPosition = PAGE_HEADER_SIZE + slotIndex * SLOT_ENTRY_SIZE;
  int recordOffset = readInt(bytes, slotPosition);
  int recordLength =
      readInt(bytes, slotPosition + static_cast<int>(sizeof(int)));

  // Create a vector of the right size and copy the record bytes into it.
  std::vector<char> record(static_cast<size_t>(recordLength));
  if (recordLength > 0) {
    std::memcpy(record.data(), bytes.data() + recordOffset,
                static_cast<size_t>(recordLength));
  }
  return record;
}

// =============================================
// Row serialization (TableRow <-> raw record bytes)
// =============================================

// Converts one row into the raw bytes stored inside a page record.
// Each cell is written in order, using the type tag carried by the cell.
std::vector<char> serializeRow(const TableRow &row) {
  // Buffer that collects the encoded bytes of every cell in the row.
  std::vector<char> encodedRow;

  for (const TableCell &cell : row.cells) {
    switch (cell.type) {
    case DataType::INT:
      // INT cells take exactly 4 bytes.
      appendInt(encodedRow, cell.intValue);
      break;
    case DataType::FLOAT:
      // FLOAT cells take exactly 8 bytes.
      appendDouble(encodedRow, cell.floatValue);
      break;
    case DataType::TEXT:
      // TEXT cells are stored as [4-byte length][characters].
      appendString(encodedRow, cell.textValue);
      break;
    }
  }

  return encodedRow;
}

// Rebuilds a row from the raw bytes of a page record.
// The schema (`columns`) tells the function which type to read for each cell,
// because the type is not stored in the record itself.
TableRow deserializeRow(const std::vector<char> &record,
                        const std::vector<Column> &columns) {
  TableRow decodedRow;
  // One cell is produced per column, so reserve that space up front.
  decodedRow.cells.reserve(columns.size());

  // Cursor tracking the next unread byte of the record; each consume call
  // advances it.
  size_t readOffset = 0;

  for (const Column &column : columns) {
    switch (column.type) {
    case DataType::INT: {
      int intValue = consumeInt(record, readOffset);
      // The int constructor tags the cell as INT.
      decodedRow.cells.push_back(TableCell(intValue));
      break;
    }
    case DataType::FLOAT: {
      double floatValue = consumeDouble(record, readOffset);
      // The double constructor tags the cell as FLOAT.
      decodedRow.cells.push_back(TableCell(floatValue));
      break;
    }
    case DataType::TEXT: {
      std::string textValue = consumeString(record, readOffset);
      // The string constructor tags the cell as TEXT.
      decodedRow.cells.push_back(TableCell(textValue));
      break;
    }
    }
  }

  // If bytes remain after every column was read, the record does not match
  // the schema, so treat it as corrupt rather than returning a wrong row.
  if (readOffset != record.size()) {
    throw std::runtime_error("Row data does not match the table schema.");
  }

  return decodedRow;
}

// =============================================
// MetaPage implementation (page 0 catalog)
// =============================================

// Registers a new table in the catalog with its column definitions.
void MetaPage::addTable(const std::string &tableName,
                        const std::vector<Column> &schema) {
  // Remember the table's columns.
  tableSchemas[tableName] = schema;
  // Start the table with an empty list of data pages.
  tablePages[tableName] = {};
}

// Allocates a new page number and assigns it to `tableName`.
// Returns the page number that was assigned.
int MetaPage::addPageToTable(const std::string &tableName) {
  // Hand out the next unused page number, then advance the counter.
  int newPageNumber = nextPageNumber;
  nextPageNumber++;
  // Record that this page now belongs to the table.
  tablePages[tableName].push_back(newPageNumber);
  return newPageNumber;
}

// Serializes the catalog into a single Page so it can be written to disk.
Page MetaPage::toPage() const {
  // Byte buffer that collects the serialized catalog.
  std::vector<char> serializedCatalog;

  // Part 1: the next page number to hand out.
  appendInt(serializedCatalog, nextPageNumber);

  // Part 2: which pages belong to each table.
  // Format: [tableCount] then, per table: [name][pageCount][page numbers...]
  appendInt(serializedCatalog, static_cast<int>(tablePages.size()));
  for (const auto &tableEntry : tablePages) {
    appendString(serializedCatalog, tableEntry.first); // table name
    appendInt(serializedCatalog,
              static_cast<int>(tableEntry.second.size())); // number of pages
    for (int pageNumber : tableEntry.second) {
      appendInt(serializedCatalog, pageNumber); // each page number
    }
  }

  // Part 3: the column definitions of each table.
  // Format: [tableCount] then, per table: [name][columnCount][colName,
  // colType]...
  appendInt(serializedCatalog, static_cast<int>(tableSchemas.size()));
  for (const auto &tableEntry : tableSchemas) {
    appendString(serializedCatalog, tableEntry.first); // table name
    appendInt(serializedCatalog,
              static_cast<int>(tableEntry.second.size())); // number of columns
    for (const Column &column : tableEntry.second) {
      appendString(serializedCatalog, column.name); // column name
      appendInt(serializedCatalog,
                static_cast<int>(column.type)); // type stored as an int
    }
  }

  // Store the whole serialized catalog as one record inside a fresh Page.
  Page catalogPage;
  if (!catalogPage.addRecord(serializedCatalog)) {
    // The catalog is too large for one page; signal the failure.
    throw std::runtime_error("MetaPage catalog exceeded single page capacity.");
  }
  return catalogPage;
}

// Rebuilds a MetaPage by reading the serialized catalog stored in `page`.
// This is the reverse of toPage() and must read fields in the same order.
MetaPage MetaPage::fromPage(const Page &page) {
  MetaPage catalog;

  // A page with no records means nothing was saved yet, so return an empty
  // catalog.
  if (page.recordCount() == 0) {
    return catalog;
  }

  // The catalog is stored as the page's first (and only) record.
  std::vector<char> serializedCatalog = page.readRecord(0);
  // Cursor tracking the next unread byte; each consume call advances it.
  size_t readOffset = 0;

  // Part 1: read the next page number.
  catalog.nextPageNumber = consumeInt(serializedCatalog, readOffset);

  // Part 2: read which pages belong to each table.
  int tableCount = consumeInt(serializedCatalog, readOffset);
  for (int tableIndex = 0; tableIndex < tableCount; tableIndex++) {
    std::string tableName = consumeString(serializedCatalog, readOffset);
    int pageCountForTable = consumeInt(serializedCatalog, readOffset);
    std::vector<int> pageNumbers;
    // Reserve space up front to avoid repeated reallocation while filling.
    pageNumbers.reserve(static_cast<size_t>(pageCountForTable));
    for (int pageIndex = 0; pageIndex < pageCountForTable; pageIndex++) {
      pageNumbers.push_back(consumeInt(serializedCatalog, readOffset));
    }
    catalog.tablePages[tableName] = pageNumbers;
  }

  // Part 3: read the column definitions of each table.
  int schemaTableCount = consumeInt(serializedCatalog, readOffset);
  for (int tableIndex = 0; tableIndex < schemaTableCount; tableIndex++) {
    std::string tableName = consumeString(serializedCatalog, readOffset);
    int columnCount = consumeInt(serializedCatalog, readOffset);
    std::vector<Column> columns;
    columns.reserve(static_cast<size_t>(columnCount));
    for (int columnIndex = 0; columnIndex < columnCount; columnIndex++) {
      Column column;
      column.name = consumeString(serializedCatalog, readOffset);
      // The type was saved as a plain int; convert it back to the DataType
      // enum.
      int rawTypeValue = consumeInt(serializedCatalog, readOffset);
      column.type = static_cast<DataType>(rawTypeValue);
      columns.push_back(column);
    }
    catalog.tableSchemas[tableName] = columns;
  }

  return catalog;
}
