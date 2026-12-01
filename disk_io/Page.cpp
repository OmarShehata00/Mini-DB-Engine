#include "disk_io/disk_io.hpp"

#include <cstring>   // std::memcpy
#include <stdexcept> // std::out_of_range, std::runtime_error

// =============================================
// Small helper functions for reading/writing ints
// inside the raw `char` byte array safely.
// =============================================

namespace {

// Size of the page header: two ints (slotCount and dataStart).
const int HEADER_SIZE = static_cast<int>(sizeof(int)) * 2;

// Size of one slot entry: two ints (recordOffset and recordLength).
const int SLOT_SIZE = static_cast<int>(sizeof(int)) * 2;

// Reads a 4-byte int from `bytes` at byte position `pos`.
int readInt(const std::vector<char> &bytes, int pos) {
  int value = 0;
  std::memcpy(&value, bytes.data() + pos, sizeof(int));
  return value;
}

// Writes a 4-byte int `value` into `bytes` at byte position `pos`.
void writeInt(std::vector<char> &bytes, int pos, int value) {
  std::memcpy(bytes.data() + pos, &value, sizeof(int));
}

// Appends a 4-byte int to a dynamic byte buffer `out`.
void appendInt(std::vector<char> &out, int value) {
  const char *raw = reinterpret_cast<const char *>(&value);
  out.insert(out.end(), raw, raw + sizeof(int));
}

// Reads a 4-byte int from a dynamic byte buffer `buf` at `offset`,
// advancing `offset` by sizeof(int).
int consumeInt(const std::vector<char> &buf, size_t &offset) {
  if (offset + sizeof(int) > buf.size()) {
    throw std::runtime_error("Corrupt catalog data while reading int.");
  }
  int value = 0;
  std::memcpy(&value, buf.data() + offset, sizeof(int));
  offset += sizeof(int);
  return value;
}

// Appends a std::string as [4-byte length][characters].
void appendString(std::vector<char> &out, const std::string &str) {
  appendInt(out, static_cast<int>(str.size()));
  out.insert(out.end(), str.begin(), str.end());
}

// Reads a [4-byte length][characters] string from `buf`, advancing `offset`.
std::string consumeString(const std::vector<char> &buf, size_t &offset) {
  int len = consumeInt(buf, offset);
  if (len < 0 || offset + static_cast<size_t>(len) > buf.size()) {
    throw std::runtime_error("Corrupt catalog data while reading string.");
  }
  std::string str(buf.data() + offset, buf.data() + offset + len);
  offset += static_cast<size_t>(len);
  return str;
}

} // namespace

// =============================================
// Page implementation (slotted page)
// =============================================

Page::Page() : bytes(PAGE_SIZE, 0) {
  // Start with 0 slots and the record area at the very end of the page.
  writeInt(bytes, 0, 0);
  writeInt(bytes, static_cast<int>(sizeof(int)), PAGE_SIZE);
}

int Page::recordCount() const {
  // First 4 bytes of the page store how many slots/records exist.
  return readInt(bytes, 0);
}

bool Page::hasSpaceFor(int recordSize) const {
  // Negative record sizes are invalid.
  if (recordSize < 0) {
    return false;
  }

  int slotCount = readInt(bytes, 0);
  int dataStart = readInt(bytes, static_cast<int>(sizeof(int)));

  // Slots grow forward from HEADER_SIZE; records sit from dataStart to
  // PAGE_SIZE.
  int slotAreaEnd = HEADER_SIZE + slotCount * SLOT_SIZE;
  int freeBytes = dataStart - slotAreaEnd;

  // Adding a record needs both the record's bytes and a new slot entry.
  int neededBytes = recordSize + SLOT_SIZE;
  return freeBytes >= neededBytes;
}

bool Page::addRecord(const std::vector<char> &record) {
  int recLen = static_cast<int>(record.size());

  // Check if the record plus its new slot fit in the free space.
  if (!hasSpaceFor(recLen)) {
    return false;
  }

  int slotCount = readInt(bytes, 0);
  int dataStart = readInt(bytes, static_cast<int>(sizeof(int)));

  // Move record boundary backward to make room for this record.
  int newDataStart = dataStart - recLen;
  if (recLen > 0) {
    std::memcpy(bytes.data() + newDataStart, record.data(),
                static_cast<size_t>(recLen));
  }

  // Write the new slot at the end of the slot table.
  int slotPos = HEADER_SIZE + slotCount * SLOT_SIZE;
  writeInt(bytes, slotPos, newDataStart);
  writeInt(bytes, slotPos + static_cast<int>(sizeof(int)), recLen);

  // Update the page header: one more slot and new record start offset.
  writeInt(bytes, 0, slotCount + 1);
  writeInt(bytes, static_cast<int>(sizeof(int)), newDataStart);

  // Keep member counters in sync as well.
  numRecord = slotCount + 1;
  recordSIze = recLen;

  return true;
}

std::vector<char> Page::readRecord(int slot) const {
  int slotCount = readInt(bytes, 0);

  // Make sure the requested slot index is valid.
  if (slot < 0 || slot >= slotCount) {
    throw std::out_of_range("Page slot index out of range.");
  }

  // Look up the record's offset and length in its slot entry.
  int slotPos = HEADER_SIZE + slot * SLOT_SIZE;
  int recOffset = readInt(bytes, slotPos);
  int recLen = readInt(bytes, slotPos + static_cast<int>(sizeof(int)));

  // Copy and return the record bytes.
  std::vector<char> record(static_cast<size_t>(recLen));
  if (recLen > 0) {
    std::memcpy(record.data(), bytes.data() + recOffset,
                static_cast<size_t>(recLen));
  }
  return record;
}

// =============================================
// MetaPage implementation (page 0 catalog)
// =============================================

void MetaPage::addTable(const std::string &tableName,
                        const std::vector<Column> &schema) {
  // Store the column list and start with an empty list of data pages.
  tableSchemas[tableName] = schema;
  tablePages[tableName] = {};
}

int MetaPage::addPageToTable(const std::string &tableName) {
  // Allocate the next available page number and attach it to the table.
  int pageNum = nextPageNumber;
  nextPageNumber++;
  tablePages[tableName].push_back(pageNum);
  return pageNum;
}

Page MetaPage::toPage() const {
  std::vector<char> buf;

  // 1. Write nextPageNumber.
  appendInt(buf, nextPageNumber);

  // 2. Write tablePages map: [tableCount] -> for each:
  // [name][pageCount][pages...]
  appendInt(buf, static_cast<int>(tablePages.size()));
  for (const auto &entry : tablePages) {
    appendString(buf, entry.first);
    appendInt(buf, static_cast<int>(entry.second.size()));
    for (int pageNum : entry.second) {
      appendInt(buf, pageNum);
    }
  }

  // 3. Write tableSchemas map: [schemaCount] -> for each:
  // [name][colCount][colName, colType]...
  appendInt(buf, static_cast<int>(tableSchemas.size()));
  for (const auto &entry : tableSchemas) {
    appendString(buf, entry.first);
    appendInt(buf, static_cast<int>(entry.second.size()));
    for (const Column &col : entry.second) {
      appendString(buf, col.name);
      appendInt(buf, static_cast<int>(col.type));
    }
  }

  // Pack the serialized catalog into a single slotted Page.
  Page page;
  if (!page.addRecord(buf)) {
    throw std::runtime_error("MetaPage catalog exceeded single page capacity.");
  }
  return page;
}

MetaPage MetaPage::fromPage(const Page &page) {
  MetaPage meta;

  // If the page has no records yet, return a default empty MetaPage.
  if (page.recordCount() == 0) {
    return meta;
  }

  std::vector<char> buf = page.readRecord(0);
  size_t offset = 0;

  // 1. Read nextPageNumber.
  meta.nextPageNumber = consumeInt(buf, offset);

  // 2. Read tablePages map.
  int tablePageCount = consumeInt(buf, offset);
  for (int i = 0; i < tablePageCount; i++) {
    std::string tableName = consumeString(buf, offset);
    int numPagesForTable = consumeInt(buf, offset);
    std::vector<int> pages;
    pages.reserve(static_cast<size_t>(numPagesForTable));
    for (int j = 0; j < numPagesForTable; j++) {
      pages.push_back(consumeInt(buf, offset));
    }
    meta.tablePages[tableName] = pages;
  }

  // 3. Read tableSchemas map.
  int schemaCount = consumeInt(buf, offset);
  for (int i = 0; i < schemaCount; i++) {
    std::string tableName = consumeString(buf, offset);
    int colCount = consumeInt(buf, offset);
    std::vector<Column> cols;
    cols.reserve(static_cast<size_t>(colCount));
    for (int j = 0; j < colCount; j++) {
      Column col;
      col.name = consumeString(buf, offset);
      int rawType = consumeInt(buf, offset);
      col.type = static_cast<DataType>(rawType);
      cols.push_back(col);
    }
    meta.tableSchemas[tableName] = cols;
  }

  return meta;
}
