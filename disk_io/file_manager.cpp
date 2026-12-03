#include "disk_io/disk_io.hpp"

#include <fstream>   // std::ifstream, std::ofstream, std::fstream: file streams
#include <stdexcept> // std::runtime_error, std::out_of_range: error types

// =============================================
// FileManager implementation (whole-page file access)
// =============================================

namespace {

// Converts a page number into its byte position in the file.
// The multiplication is done with a 64-bit type so very large files
// do not overflow a regular int.
std::streamoff pageNumberToByteOffset(int pageNumber) {
  return static_cast<std::streamoff>(pageNumber) *
         static_cast<std::streamoff>(PAGE_SIZE);
}

} // namespace

// Prepares the file at `path` and works out how many pages it already holds.
FileManager::FileManager(const std::string &path)
    : filePath(path), numPages(0) {
  // Try to open the file for reading, positioned at its end (std::ios::ate)
  // so the current position equals the file size in bytes.
  std::ifstream existingFile(filePath, std::ios::binary | std::ios::ate);

  if (!existingFile.is_open()) {
    // The file does not exist yet, so create it empty.
    // Opening an ofstream creates the file; it is closed when it goes
    // out of scope.
    std::ofstream newFile(filePath, std::ios::binary);
    if (!newFile.is_open()) {
      throw std::runtime_error("Could not create database file: " + filePath);
    }
    // A new file contains no pages.
    numPages = 0;
    return;
  }

  // The read position is at the end of the file, so it is the size in bytes.
  std::streamoff fileSizeInBytes = existingFile.tellg();

  // A valid file is made of complete pages only. A leftover partial page
  // means the file was cut short or damaged.
  if (fileSizeInBytes % PAGE_SIZE != 0) {
    throw std::runtime_error("Database file size is not a whole number of "
                             "pages: " +
                             filePath);
  }

  numPages = static_cast<int>(fileSizeInBytes / PAGE_SIZE);
}

// Returns how many complete pages are currently in the file.
int FileManager::pageCount() const { return numPages; }

// Reads the page stored at `pageNumber` from disk.
Page FileManager::readPage(int pageNumber) const {
  // Only pages that already exist can be read.
  if (pageNumber < 0 || pageNumber >= numPages) {
    throw std::out_of_range("Cannot read a page that does not exist.");
  }

  // Open the file for reading in binary mode so no bytes are translated.
  std::ifstream inputFile(filePath, std::ios::binary);
  if (!inputFile.is_open()) {
    throw std::runtime_error("Could not open database file for reading: " +
                             filePath);
  }

  // Jump to the first byte of the requested page.
  inputFile.seekg(pageNumberToByteOffset(pageNumber));

  // Read exactly one page worth of bytes into a buffer of the same size.
  std::vector<char> pageBytes(PAGE_SIZE);
  inputFile.read(pageBytes.data(), PAGE_SIZE);

  // If the stream failed or fewer bytes than a full page arrived,
  // the file is damaged.
  if (!inputFile || inputFile.gcount() != PAGE_SIZE) {
    throw std::runtime_error("Could not read a full page from: " + filePath);
  }

  // Wrap the raw bytes in a Page object.
  return Page::fromRawBytes(pageBytes);
}

// Writes `page` to disk at the position belonging to `pageNumber`.
// appends a page when pageNumber == Page count
void FileManager::writePage(int pageNumber, const Page &page) {
  // Allowed targets: an existing page (overwrite) or the next page number
  // (append). Anything further would leave an unwritten gap in the file.
  if (pageNumber < 0 || pageNumber > numPages) {
    throw std::out_of_range("Cannot write a page beyond the end of the file.");
  }

  // Open for both reading and writing WITHOUT truncating, so the pages
  // that are not being written keep their contents.
  std::fstream outputFile(filePath,
                          std::ios::binary | std::ios::in | std::ios::out);
  if (!outputFile.is_open()) {
    throw std::runtime_error("Could not open database file for writing: " +
                             filePath);
  }

  // Jump to the first byte of the target page.
  outputFile.seekp(pageNumberToByteOffset(pageNumber));

  // Write the page's raw bytes. A page always holds exactly PAGE_SIZE bytes.
  const std::vector<char> &pageBytes = page.rawBytes();
  outputFile.write(pageBytes.data(), static_cast<std::streamsize>(PAGE_SIZE));

  // Push the bytes out of the stream's buffer so they reach the file
  // before this function returns.
  outputFile.flush();

  // Verify that the write actually succeeded (disk full, permission error).
  if (!outputFile) {
    throw std::runtime_error("Failed while writing a page to: " + filePath);
  }

  // Appending a new page grows the file by one page.
  if (pageNumber == numPages) {
    numPages++;
  }
}
