// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/dir_comparer.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <functional>
#include <map>
#include <system_error>
#include <utility>

#include "fix_hangul_filename/hangul_composer.h"
#include "fix_hangul_filename/name_fixer.h"

namespace fix_hangul_filename {
namespace fs = std::filesystem;

namespace {

std::string ErrorText(const std::error_code& ec) {
  return ec.message() + " (code " + std::to_string(ec.value()) + ")";
}

// An entry found while walking one tree.
struct ScannedEntry {
  fs::path raw_relative;  // Relative path as stored on disk.
  EntryInfo info;
};

// Keyed by the NFC relative path. std::map keeps a directory right before
// its own contents, which CompareDirectories() relies on.
using ScanMap = std::map<fs::path, ScannedEntry>;

// Problems found while walking: e.g. two names that become equal after NFC
// composition. Reported as error rows.
struct ScanProblem {
  fs::path relative_path;
  fs::path path;
  std::string error;
};

EntryKind KindOf(const fs::directory_entry& entry, std::error_code& ec) {
  const fs::file_status status = entry.symlink_status(ec);
  if (ec) return EntryKind::kOther;
  if (fs::is_symlink(status)) return EntryKind::kOther;
  if (fs::is_directory(status)) return EntryKind::kDirectory;
  if (fs::is_regular_file(status)) return EntryKind::kFile;
  return EntryKind::kOther;
}

class TreeScanner {
 public:
  // |on_entry| (optional) is called once per entry found.
  TreeScanner(std::ostream& log, ScanMap* entries,
              std::vector<ScanProblem>* problems,
              std::function<void()> on_entry)
      : log_(log),
        entries_(entries),
        problems_(problems),
        on_entry_(std::move(on_entry)) {}

  // Lists |dir| (whose relative path is |raw_relative|) and descends into
  // its subdirectories. Returns an error text if |dir| itself could not be
  // listed; such a directory is marked as an error by the caller.
  std::string Walk(const fs::path& dir, const fs::path& raw_relative) {
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    if (ec) return ErrorText(ec);

    const fs::directory_iterator end;
    while (it != end) {
      if (on_entry_) on_entry_();
      Add(*it, raw_relative / it->path().filename());
      it.increment(ec);
      if (ec) {
        // The iterator is unusable after an error; the rest of this
        // directory cannot be listed.
        return ErrorText(ec);
      }
    }
    return {};
  }

 private:
  void Add(const fs::directory_entry& entry, const fs::path& raw_relative) {
    ScannedEntry scanned;
    scanned.raw_relative = raw_relative;
    EntryInfo& info = scanned.info;
    info.path = entry.path();

    std::error_code ec;
    info.kind = KindOf(entry, ec);
    if (ec) info.error = ErrorText(ec);
    if (info.kind == EntryKind::kFile) {
      info.size = entry.file_size(ec);
      if (ec) info.error = ErrorText(ec);
    }
    const fs::file_time_type mtime = entry.last_write_time(ec);
    if (!ec) info.mtime = mtime;

    const fs::path key = NormalizeRelativePath(raw_relative);
    if (entries_->count(key) > 0) {
      problems_->push_back(
          {key, info.path,
           "another entry has the same name after NFC composition: " +
               ToUtf8(entries_->at(key).info.path)});
      log_ << "[ERROR] Duplicate name after NFC composition: "
           << ToUtf8(info.path) << '\n';
      return;
    }

    const bool descend = info.kind == EntryKind::kDirectory;
    auto& stored = (*entries_)[key] = std::move(scanned);
    if (descend) {
      std::string error = Walk(stored.info.path, raw_relative);
      if (!error.empty()) {
        log_ << "[ERROR] Cannot list " << ToUtf8(stored.info.path) << ": "
             << error << '\n';
        // References into std::map stay valid while it grows.
        stored.info.error = std::move(error);
      }
    }
  }

  std::ostream& log_;
  ScanMap* entries_;
  std::vector<ScanProblem>* problems_;
  std::function<void()> on_entry_;
};

// Returns true if |path| is |prefix| or lies below it.
bool IsSameOrUnder(const fs::path& path, const fs::path& prefix) {
  auto p = path.begin();
  for (auto q = prefix.begin(); q != prefix.end(); ++q, ++p) {
    if (p == path.end() || *p != *q) return false;
  }
  return true;
}

std::string_view KindName(EntryKind kind) {
  switch (kind) {
    case EntryKind::kFile:
      return "file";
    case EntryKind::kDirectory:
      return "dir";
    case EntryKind::kOther:
      return "other";
    case EntryKind::kNone:
      break;
  }
  return "";
}

std::string KindColumn(const CompareEntry& entry) {
  const EntryKind a = entry.a.kind;
  const EntryKind b = entry.b.kind;
  if (a == EntryKind::kNone) return std::string(KindName(b));
  if (b == EntryKind::kNone || a == b) return std::string(KindName(a));
  return std::string(KindName(a)) + "/" + std::string(KindName(b));
}

std::string FormatSeconds(double seconds) {
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%.3f", seconds);
  return buffer;
}

// Adds a row for a key that exists on one side only.
void AddOneSided(const ScannedEntry& scanned, bool in_a,
                 std::vector<CompareEntry>* out, CompareStats* stats) {
  CompareEntry entry;
  entry.relative_path = NormalizeRelativePath(scanned.raw_relative);
  (in_a ? entry.a : entry.b) = scanned.info;
  if (!scanned.info.error.empty()) {
    entry.status = CompareStatus::kError;
    entry.error = scanned.info.error;
    ++stats->errors;
  } else {
    entry.status = in_a ? CompareStatus::kOnlyInA : CompareStatus::kOnlyInB;
    ++(in_a ? stats->only_in_a : stats->only_in_b);
  }
  out->push_back(std::move(entry));
}

}  // namespace

fs::path NormalizeRelativePath(const fs::path& relative) {
  fs::path result;
  for (const fs::path& component : relative) {
    result /= fs::path(ComposeHangul(component.wstring()));
  }
  return result;
}

FileCompareResult CompareFileContents(
    const fs::path& a, const fs::path& b, std::size_t buffer_size,
    const std::function<void(std::uintmax_t)>& on_read) {
  FileCompareResult result;
  std::ifstream file_a(a, std::ios::binary);
  if (!file_a) {
    result.error = "cannot open " + ToUtf8(a);
    return result;
  }
  std::ifstream file_b(b, std::ios::binary);
  if (!file_b) {
    result.error = "cannot open " + ToUtf8(b);
    return result;
  }

  if (buffer_size == 0) buffer_size = 1;
  std::vector<char> buffer_a(buffer_size);
  std::vector<char> buffer_b(buffer_size);
  std::uintmax_t offset = 0;
  while (true) {
    file_a.read(buffer_a.data(), static_cast<std::streamsize>(buffer_size));
    file_b.read(buffer_b.data(), static_cast<std::streamsize>(buffer_size));
    if (file_a.bad() || file_b.bad()) {
      result.error = "read failed at offset " + std::to_string(offset);
      return result;
    }
    const auto read_a = static_cast<std::size_t>(file_a.gcount());
    const auto read_b = static_cast<std::size_t>(file_b.gcount());
    const std::size_t common = std::min(read_a, read_b);
    if (on_read && common > 0) on_read(common);

    const auto mismatch = std::mismatch(
        buffer_a.begin(), buffer_a.begin() + common, buffer_b.begin());
    if (mismatch.first != buffer_a.begin() + common) {
      result.first_diff_offset =
          offset +
          static_cast<std::uintmax_t>(mismatch.first - buffer_a.begin());
      return result;
    }
    if (read_a != read_b) {
      // One file ended earlier (e.g. it changed while being read).
      result.first_diff_offset = offset + common;
      return result;
    }
    if (read_a == 0) break;
    offset += read_a;
  }
  result.identical = true;
  return result;
}

std::vector<CompareEntry> CompareDirectories(const fs::path& a,
                                             const fs::path& b,
                                             const CompareOptions& options,
                                             std::ostream& log,
                                             CompareStats* stats) {
  std::vector<CompareEntry> result;
  ScanMap entries_a;
  ScanMap entries_b;
  std::vector<ScanProblem> problems_a;
  std::vector<ScanProblem> problems_b;

  CompareProgress progress;
  const auto report_progress = [&options, &progress]() {
    if (options.progress) options.progress(progress);
  };

  const auto scan_root = [&](const fs::path& root, ScanMap* entries,
                             std::vector<ScanProblem>* problems, bool in_a) {
    progress.phase =
        in_a ? ProgressPhase::kScanningA : ProgressPhase::kScanningB;
    progress.entries_scanned = 0;
    report_progress();
    TreeScanner scanner(log, entries, problems, [&]() {
      ++progress.entries_scanned;
      report_progress();
    });
    const std::string error = scanner.Walk(root, fs::path());
    if (error.empty()) return;
    log << "[ERROR] Cannot list " << ToUtf8(root) << ": " << error << '\n';
    CompareEntry entry;
    entry.status = CompareStatus::kError;
    entry.relative_path = ".";
    EntryInfo& info = in_a ? entry.a : entry.b;
    info.path = root;
    info.kind = EntryKind::kDirectory;
    entry.error = error;
    result.push_back(std::move(entry));
    ++stats->errors;
  };
  scan_root(a, &entries_a, &problems_a, /*in_a=*/true);
  scan_root(b, &entries_b, &problems_b, /*in_a=*/false);

  // File pairs are compared after the merge, so that the totals for the
  // progress report are known up front.
  std::vector<std::size_t> pending;

  // Directories reported as a whole (one-sided, mismatched or unreadable).
  // Their contents are not listed again.
  std::vector<fs::path> covered;
  const auto is_covered = [&covered](const fs::path& key) {
    return !covered.empty() && IsSameOrUnder(key, covered.back());
  };
  const auto cover = [&covered](const CompareEntry& entry) {
    if (entry.a.kind == EntryKind::kDirectory ||
        entry.b.kind == EntryKind::kDirectory) {
      covered.push_back(entry.relative_path);
    }
  };

  auto it_a = entries_a.begin();
  auto it_b = entries_b.begin();
  while (it_a != entries_a.end() || it_b != entries_b.end()) {
    const bool take_a = it_b == entries_b.end() ||
                        (it_a != entries_a.end() && it_a->first < it_b->first);
    const bool take_b = it_a == entries_a.end() ||
                        (it_b != entries_b.end() && it_b->first < it_a->first);
    const fs::path& key = take_b ? it_b->first : it_a->first;

    // |covered| only ever holds ancestors of later keys, because keys are
    // visited in order; drop entries we have moved past.
    while (!covered.empty() && !IsSameOrUnder(key, covered.back())) {
      covered.pop_back();
    }
    if (is_covered(key)) {
      if (!take_b) ++it_a;
      if (!take_a) ++it_b;
      continue;
    }

    if (take_a) {
      AddOneSided(it_a->second, /*in_a=*/true, &result, stats);
      cover(result.back());
      ++it_a;
      continue;
    }
    if (take_b) {
      AddOneSided(it_b->second, /*in_a=*/false, &result, stats);
      cover(result.back());
      ++it_b;
      continue;
    }

    // The key exists on both sides.
    CompareEntry entry;
    entry.relative_path = key;
    entry.a = it_a->second.info;
    entry.b = it_b->second.info;
    entry.name_normalized =
        it_a->second.raw_relative != it_b->second.raw_relative;
    ++it_a;
    ++it_b;

    bool report = true;
    if (!entry.a.error.empty() || !entry.b.error.empty()) {
      entry.status = CompareStatus::kError;
      entry.error = !entry.a.error.empty() ? "a: " + entry.a.error
                                           : "b: " + entry.b.error;
      ++stats->errors;
    } else if (entry.a.kind != entry.b.kind) {
      entry.status = CompareStatus::kTypeMismatch;
      ++stats->type_mismatch;
    } else if (entry.a.kind == EntryKind::kDirectory) {
      report = false;  // Same directory on both sides: compare its contents.
    } else if (entry.a.kind == EntryKind::kOther) {
      entry.status = CompareStatus::kError;
      entry.error = "not a regular file (symlink or special file), skipped";
      ++stats->errors;
    } else {
      // A file pair: decided below, once all pairs are known.
      entry.status = CompareStatus::kIdentical;
      pending.push_back(result.size());
      ++progress.files_total;
      if (entry.a.size == entry.b.size) progress.bytes_total += entry.a.size;
    }

    if (report) {
      result.push_back(std::move(entry));
      if (result.back().status != CompareStatus::kIdentical &&
          result.back().status != CompareStatus::kContentDiffers &&
          result.back().status != CompareStatus::kSizeDiffers) {
        cover(result.back());
      }
    }
  }

  // Compare the file pairs: size first, then byte by byte.
  progress.phase = ProgressPhase::kComparing;
  report_progress();
  for (const std::size_t index : pending) {
    CompareEntry& entry = result[index];
    ++stats->files_compared;
    if (entry.a.size != entry.b.size) {
      entry.status = CompareStatus::kSizeDiffers;
      ++stats->size_differs;
    } else {
      const std::uintmax_t bytes_before = progress.bytes_done;
      const FileCompareResult compared =
          CompareFileContents(entry.a.path, entry.b.path, options.buffer_size,
                              [&](std::uintmax_t bytes) {
                                progress.bytes_done += bytes;
                                report_progress();
                              });
      // Count the unread rest too (early stop at a difference, errors).
      progress.bytes_done = bytes_before + entry.a.size;
      if (!compared.error.empty()) {
        entry.status = CompareStatus::kError;
        entry.error = compared.error;
        ++stats->errors;
        log << "[ERROR] " << compared.error << '\n';
      } else if (compared.identical) {
        entry.status = CompareStatus::kIdentical;
        ++stats->identical;
      } else {
        entry.status = CompareStatus::kContentDiffers;
        entry.first_diff_offset = compared.first_diff_offset;
        ++stats->content_differs;
      }
    }
    ++progress.files_done;
    report_progress();
  }
  progress.phase = ProgressPhase::kDone;
  report_progress();
  if (!options.include_identical) {
    std::erase_if(result, [](const CompareEntry& entry) {
      return entry.status == CompareStatus::kIdentical;
    });
  }

  // Names that collided after NFC composition.
  const auto add_problems = [&](const std::vector<ScanProblem>& problems,
                                bool in_a) {
    for (const ScanProblem& problem : problems) {
      CompareEntry entry;
      entry.status = CompareStatus::kError;
      entry.relative_path = problem.relative_path;
      EntryInfo& info = in_a ? entry.a : entry.b;
      info.path = problem.path;
      entry.error = problem.error;
      result.push_back(std::move(entry));
      ++stats->errors;
    }
  };
  add_problems(problems_a, /*in_a=*/true);
  add_problems(problems_b, /*in_a=*/false);

  std::stable_sort(result.begin(), result.end(),
                   [](const CompareEntry& x, const CompareEntry& y) {
                     return x.relative_path < y.relative_path;
                   });
  return result;
}

std::string_view StatusName(CompareStatus status) {
  switch (status) {
    case CompareStatus::kIdentical:
      return "identical";
    case CompareStatus::kContentDiffers:
      return "content_differs";
    case CompareStatus::kSizeDiffers:
      return "size_differs";
    case CompareStatus::kOnlyInA:
      return "only_in_a";
    case CompareStatus::kOnlyInB:
      return "only_in_b";
    case CompareStatus::kTypeMismatch:
      return "type_mismatch";
    case CompareStatus::kError:
      return "error";
  }
  return "unknown";
}

std::string FormatLocalTime(fs::file_time_type time) {
  using std::chrono::duration_cast;
  using std::chrono::seconds;
  // clock_cast works with every C++20 standard library; file_clock::to_sys
  // is optional (MSVC's file clock only provides to_utc/from_utc).
  const auto system_time =
      std::chrono::clock_cast<std::chrono::system_clock>(time);
  const std::time_t t = std::chrono::system_clock::to_time_t(
      std::chrono::time_point_cast<std::chrono::system_clock::duration>(
          system_time));

  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local, &t) != 0) return {};
#else
  if (localtime_r(&t, &local) == nullptr) return {};
#endif

  // UTC offset: the local calendar fields read as if they were UTC, minus
  // the actual instant.
  const std::chrono::year_month_day date{
      std::chrono::year{local.tm_year + 1900},
      std::chrono::month{static_cast<unsigned>(local.tm_mon + 1)},
      std::chrono::day{static_cast<unsigned>(local.tm_mday)}};
  const auto local_as_utc =
      std::chrono::sys_days{date} + std::chrono::hours{local.tm_hour} +
      std::chrono::minutes{local.tm_min} + seconds{local.tm_sec};
  const long long offset_minutes =
      duration_cast<std::chrono::minutes>(
          local_as_utc - std::chrono::system_clock::from_time_t(t))
          .count();
  const char sign = offset_minutes < 0 ? '-' : '+';
  const long long abs_minutes =
      offset_minutes < 0 ? -offset_minutes : offset_minutes;

  char buffer[64];
  std::snprintf(
      buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02d%c%02lld:%02lld",
      local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
      local.tm_min, local.tm_sec, sign, abs_minutes / 60, abs_minutes % 60);
  return buffer;
}

std::string EscapeCsvField(std::string_view field) {
  if (field.find_first_of(",\"\r\n") == std::string_view::npos) {
    return std::string(field);
  }
  std::string quoted = "\"";
  for (const char c : field) {
    if (c == '"') quoted += '"';
    quoted += c;
  }
  quoted += '"';
  return quoted;
}

void WriteCsv(const std::vector<CompareEntry>& entries, std::ostream& out) {
  constexpr std::string_view kBom = "\xEF\xBB\xBF";
  constexpr std::string_view kEol = "\r\n";
  out << kBom
      << "status,kind,relative_path,a_path,b_path,a_size,b_size,size_diff,"
         "a_mtime,b_mtime,newer,mtime_diff_sec,first_diff_offset,"
         "name_normalized,error"
      << kEol;

  for (const CompareEntry& entry : entries) {
    const bool a_file = entry.a.kind == EntryKind::kFile;
    const bool b_file = entry.b.kind == EntryKind::kFile;
    const bool both_exist =
        entry.a.kind != EntryKind::kNone && entry.b.kind != EntryKind::kNone;

    std::vector<std::string> fields;
    fields.emplace_back(StatusName(entry.status));
    fields.push_back(KindColumn(entry));
    fields.push_back(ToUtf8(fs::path(entry.relative_path).make_preferred()));
    fields.push_back(ToUtf8(entry.a.path));
    fields.push_back(ToUtf8(entry.b.path));
    fields.push_back(a_file ? std::to_string(entry.a.size) : "");
    fields.push_back(b_file ? std::to_string(entry.b.size) : "");
    if (a_file && b_file) {
      const auto diff = static_cast<long long>(entry.b.size) -
                        static_cast<long long>(entry.a.size);
      fields.push_back(std::to_string(diff));
    } else {
      fields.emplace_back();
    }
    fields.push_back(entry.a.mtime ? FormatLocalTime(*entry.a.mtime) : "");
    fields.push_back(entry.b.mtime ? FormatLocalTime(*entry.b.mtime) : "");
    if (entry.a.mtime && entry.b.mtime) {
      const auto diff = *entry.b.mtime - *entry.a.mtime;
      fields.emplace_back(diff.count() > 0   ? "b"
                          : diff.count() < 0 ? "a"
                                             : "same");
      fields.push_back(
          FormatSeconds(std::chrono::duration<double>(diff).count()));
    } else {
      fields.emplace_back();
      fields.emplace_back();
    }
    fields.push_back(entry.first_diff_offset
                         ? std::to_string(*entry.first_diff_offset)
                         : "");
    fields.emplace_back(both_exist ? (entry.name_normalized ? "yes" : "no")
                                   : "");
    fields.push_back(entry.error);

    for (std::size_t i = 0; i < fields.size(); ++i) {
      if (i > 0) out << ',';
      out << EscapeCsvField(fields[i]);
    }
    out << kEol;
  }
}

}  // namespace fix_hangul_filename
