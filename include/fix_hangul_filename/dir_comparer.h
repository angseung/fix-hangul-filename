// Copyright 2026 Playidea Lab
//
// Compares two directory trees that are expected to have the same layout.
// Entries are paired by relative path, with Hangul in every path component
// composed to NFC first, so a tree copied from macOS (NFD names) still pairs
// with its Windows counterpart. Paired files are compared by size first and,
// if the sizes match, byte by byte. The result can be written as CSV.

#ifndef FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_DIR_COMPARER_H_
#define FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_DIR_COMPARER_H_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace fix_hangul_filename {

enum class EntryKind {
  kNone,       // The entry does not exist on this side.
  kFile,       // Regular file.
  kDirectory,  // Directory (not a symlink to one).
  kOther,      // Symlink, junction or special file. Not compared.
};

enum class CompareStatus {
  kIdentical,       // Same size and same bytes.
  kContentDiffers,  // Same size, different bytes.
  kSizeDiffers,     // Different size (contents not read).
  kOnlyInA,         // Exists only under the first directory.
  kOnlyInB,         // Exists only under the second directory.
  kTypeMismatch,    // File on one side, directory on the other, etc.
  kError,           // Could not be read or compared.
};

// One side of a compared entry.
struct EntryInfo {
  std::filesystem::path path;  // Absolute path, empty if kind is kNone.
  EntryKind kind = EntryKind::kNone;
  std::uintmax_t size = 0;  // Meaningful for regular files only.
  std::optional<std::filesystem::file_time_type> mtime;
  std::string error;  // Set if the entry (or its listing) could not be read.
};

struct CompareEntry {
  CompareStatus status = CompareStatus::kIdentical;
  // Relative path with Hangul composed to NFC. This is the pairing key.
  std::filesystem::path relative_path;
  EntryInfo a;
  EntryInfo b;
  // Both sides exist but their relative paths differ in Unicode form
  // (e.g. NFD on one side, NFC on the other).
  bool name_normalized = false;
  // First differing byte, for kContentDiffers.
  std::optional<std::uintmax_t> first_diff_offset;
  std::string error;
};

enum class ProgressPhase {
  kScanningA,  // Listing the first directory.
  kScanningB,  // Listing the second directory.
  kComparing,  // Comparing file pairs.
  kDone,
};

// Passed to CompareOptions::progress. Callbacks can be very frequent (once
// per entry while scanning, once per read chunk while comparing), so the
// receiver should throttle any output.
struct CompareProgress {
  ProgressPhase phase = ProgressPhase::kScanningA;
  std::uint64_t entries_scanned = 0;  // In the directory being scanned.
  int files_done = 0;                 // File pairs finished.
  int files_total = 0;                // File pairs on both sides.
  std::uintmax_t bytes_done = 0;      // Bytes compared (one side).
  std::uintmax_t bytes_total = 0;     // Bytes of same-size pairs (one side).
};

using ProgressFn = std::function<void(const CompareProgress&)>;

struct CompareOptions {
  // Also report identical files (default: differences only).
  bool include_identical = false;
  // Read size per file and step for the byte-by-byte comparison.
  std::size_t buffer_size = std::size_t{1} << 20;
  // Optional progress callback.
  ProgressFn progress;
};

struct CompareStats {
  int files_compared = 0;  // File pairs whose size or content was checked.
  int identical = 0;
  int content_differs = 0;
  int size_differs = 0;
  int only_in_a = 0;
  int only_in_b = 0;
  int type_mismatch = 0;
  int errors = 0;

  int Differences() const {
    return content_differs + size_differs + only_in_a + only_in_b +
           type_mismatch;
  }
};

struct FileCompareResult {
  bool identical = false;
  std::optional<std::uintmax_t> first_diff_offset;
  std::string error;  // Non-empty if a file could not be read.
};

// Composes Hangul in every component of |relative| to NFC.
std::filesystem::path NormalizeRelativePath(
    const std::filesystem::path& relative);

// Compares two files byte by byte and stops at the first difference.
// |on_read| (optional) is called with the number of bytes compared per chunk.
FileCompareResult CompareFileContents(
    const std::filesystem::path& a, const std::filesystem::path& b,
    std::size_t buffer_size,
    const std::function<void(std::uintmax_t)>& on_read = {});

// Walks both trees and returns the entries that differ (plus identical
// files if |options.include_identical| is set), sorted by relative path.
// A directory that exists only on one side, or that is a file on the other
// side, is reported once and its contents are not listed. Symlinks are not
// followed. Errors are reported as kError entries and logged to |log|.
std::vector<CompareEntry> CompareDirectories(const std::filesystem::path& a,
                                             const std::filesystem::path& b,
                                             const CompareOptions& options,
                                             std::ostream& log,
                                             CompareStats* stats);

// Short lower-case name used in the CSV, e.g. "content_differs".
std::string_view StatusName(CompareStatus status);

// Formats |time| as ISO 8601 local time with UTC offset,
// e.g. "2026-12-03T13:56:01+09:00".
std::string FormatLocalTime(std::filesystem::file_time_type time);

// Quotes |field| for CSV (RFC 4180) if it contains a comma, quote, CR or LF.
std::string EscapeCsvField(std::string_view field);

// Writes |entries| as UTF-8 CSV with a BOM (so Excel shows Hangul
// correctly) and CRLF line endings. Columns:
//   status, kind, relative_path, a_path, b_path, a_size, b_size,
//   size_diff (b - a), a_mtime, b_mtime, newer (a/b/same),
//   mtime_diff_sec (b - a), first_diff_offset, name_normalized, error
void WriteCsv(const std::vector<CompareEntry>& entries, std::ostream& out);

}  // namespace fix_hangul_filename

#endif  // FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_DIR_COMPARER_H_
