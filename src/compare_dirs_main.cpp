// Copyright 2026 Playidea Lab
//
// compare-dirs: compares every file under two directories with the same
// layout and writes the differences to a CSV file.

#include <stdio.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "fix_hangul_filename/dir_comparer.h"
#include "fix_hangul_filename/name_fixer.h"

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

#ifndef FIX_HANGUL_FILENAME_VERSION
#define FIX_HANGUL_FILENAME_VERSION "dev"
#endif

namespace fs = std::filesystem;

namespace {

constexpr int kExitSame = 0;
constexpr int kExitDifferent = 1;
constexpr int kExitUsage = 2;
constexpr int kExitOutputError = 3;

constexpr char kDefaultOutput[] = "compare-dirs.csv";

bool IsTerminal(FILE* stream) {
#ifdef _WIN32
  return _isatty(_fileno(stream)) != 0;
#else
  return isatty(fileno(stream)) != 0;
#endif
}

std::string FormatCount(std::uint64_t value) {
  std::string digits = std::to_string(value);
  for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
    digits.insert(static_cast<std::size_t>(i), ",");
  }
  return digits;
}

std::string FormatBytes(double bytes) {
  constexpr const char* kUnits[] = {"B", "KiB", "MiB", "GiB", "TiB"};
  int unit = 0;
  while (bytes >= 1024.0 && unit < 4) {
    bytes /= 1024.0;
    ++unit;
  }
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), unit == 0 ? "%.0f %s" : "%.2f %s",
                bytes, kUnits[unit]);
  return buffer;
}

std::string FormatDuration(double seconds) {
  if (seconds < 0 || seconds > 359999) return "--:--";
  const auto total = static_cast<long long>(seconds + 0.5);
  char buffer[32];
  if (total >= 3600) {
    std::snprintf(buffer, sizeof(buffer), "%lld:%02lld:%02lld", total / 3600,
                  total / 60 % 60, total % 60);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%02lld:%02lld", total / 60,
                  total % 60);
  }
  return buffer;
}

// tqdm-style progress line on stderr, redrawn in place with '\r'.
//   Comparing  45%|█████████▍          | 120/268 files, 1.20 GiB/2.60 GiB
//   [00:12<00:15, 98.30 MiB/s]
class ProgressBar {
 public:
  void Update(const fix_hangul_filename::CompareProgress& progress) {
    using fix_hangul_filename::ProgressPhase;
    const auto now = Clock::now();
    const bool phase_changed = progress.phase != last_phase_;
    if (!phase_changed && progress.phase != ProgressPhase::kDone &&
        now - last_draw_ < std::chrono::milliseconds(100)) {
      return;
    }
    if (phase_changed && progress.phase == ProgressPhase::kComparing) {
      compare_start_ = now;
    }
    last_phase_ = progress.phase;
    last_draw_ = now;

    switch (progress.phase) {
      case ProgressPhase::kScanningA:
      case ProgressPhase::kScanningB:
        Draw(std::string("Scanning ") +
             (progress.phase == ProgressPhase::kScanningA ? "A" : "B") + ": " +
             FormatCount(progress.entries_scanned) + " entries");
        break;
      case ProgressPhase::kComparing:
      case ProgressPhase::kDone:
        Draw(CompareLine(progress, now));
        break;
    }
  }

 private:
  using Clock = std::chrono::steady_clock;

  std::string CompareLine(const fix_hangul_filename::CompareProgress& progress,
                          Clock::time_point now) const {
    // Bytes drive the bar when there is anything to read; otherwise files.
    const bool by_bytes = progress.bytes_total > 0;
    double fraction =
        by_bytes ? static_cast<double>(progress.bytes_done) /
                       static_cast<double>(progress.bytes_total)
        : progress.files_total > 0
            ? static_cast<double>(progress.files_done) / progress.files_total
            : 1.0;
    fraction = std::clamp(fraction, 0.0, 1.0);

    const double elapsed =
        std::chrono::duration<double>(now - compare_start_).count();
    const double rate =
        elapsed > 0 ? static_cast<double>(progress.bytes_done) / elapsed : 0;
    const double remaining =
        fraction > 0 ? elapsed * (1.0 - fraction) / fraction : -1.0;

    char percent[8];
    std::snprintf(percent, sizeof(percent), "%3d%%",
                  static_cast<int>(fraction * 100.0));
    std::string line =
        std::string("Comparing ") + percent + "|" + Bar(fraction) + "| " +
        FormatCount(static_cast<std::uint64_t>(progress.files_done)) + "/" +
        FormatCount(static_cast<std::uint64_t>(progress.files_total)) +
        " files";
    if (by_bytes) {
      line += ", " + FormatBytes(static_cast<double>(progress.bytes_done)) +
              "/" + FormatBytes(static_cast<double>(progress.bytes_total));
    }
    line += " [" + FormatDuration(elapsed) + "<" + FormatDuration(remaining) +
            ", " + FormatBytes(rate) + "/s]";
    return line;
  }

  // Unicode block bar with 1/8 steps, like tqdm.
  static std::string Bar(double fraction) {
    constexpr int kWidth = 20;
    constexpr const char* kPartial[] = {"", "▏", "▎", "▍", "▌", "▋", "▊", "▉"};
    const int eighths = static_cast<int>(fraction * kWidth * 8);
    const int full = eighths / 8;
    std::string bar;
    for (int i = 0; i < full; ++i) bar += "█";
    int cells = full;
    if (full < kWidth) {
      bar += kPartial[eighths % 8];
      if (eighths % 8 != 0) ++cells;
    }
    bar.append(static_cast<std::size_t>(kWidth - cells), ' ');
    return bar;
  }

  // Redraws the line, padding with spaces to wipe a longer previous line.
  void Draw(const std::string& line) {
    std::string padded = line;
    const std::size_t length = DisplayLength(line);
    if (length < last_length_) padded.append(last_length_ - length, ' ');
    last_length_ = length;
    std::cerr << '\r' << padded << std::flush;
  }

  // Counts UTF-8 code points (each bar glyph is one column wide).
  static std::size_t DisplayLength(const std::string& text) {
    return static_cast<std::size_t>(std::count_if(
        text.begin(), text.end(),
        [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
  }

  fix_hangul_filename::ProgressPhase last_phase_ =
      fix_hangul_filename::ProgressPhase::kDone;
  Clock::time_point last_draw_{};
  Clock::time_point compare_start_ = Clock::now();
  std::size_t last_length_ = 0;
};

void PrintUsage(std::ostream& out) {
  out << "Usage: compare-dirs [options] <dir_a> <dir_b>\n"
         "\n"
         "Compares every file under <dir_a> and <dir_b>, which should have\n"
         "the same folder layout, and writes the differences to a CSV file.\n"
         "Files are paired by relative path (Hangul NFD/NFC names match each\n"
         "other) and compared by size, then byte by byte.\n"
         "\n"
         "Options:\n"
         "  -o, --output <file>  CSV file to write (default: "
      << kDefaultOutput
      << ")\n"
         "  --all                Also list identical files\n"
         "  --no-progress        Do not show the progress bar\n"
         "  -h, --help           Show this help\n"
         "  --version            Show version\n"
         "\n"
         "Exit codes: 0 no differences, 1 differences or errors found,\n"
         "            2 invalid arguments, 3 CSV could not be written\n";
}

int Run(const std::vector<std::string>& args,
        const std::vector<fs::path>& raw_args) {
  fix_hangul_filename::CompareOptions options;
  fs::path output = kDefaultOutput;
  std::vector<fs::path> dirs;
  bool show_progress = IsTerminal(stderr);

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    if (arg == "-o" || arg == "--output") {
      if (i + 1 >= args.size()) {
        std::cerr << arg << " needs a file name.\n\n";
        PrintUsage(std::cerr);
        return kExitUsage;
      }
      output = raw_args[++i];
    } else if (arg == "--no-progress") {
      show_progress = false;
    } else if (arg == "--all") {
      options.include_identical = true;
    } else if (arg == "-h" || arg == "--help") {
      PrintUsage(std::cout);
      return kExitSame;
    } else if (arg == "--version") {
      std::cout << "compare-dirs " << FIX_HANGUL_FILENAME_VERSION << '\n';
      return kExitSame;
    } else if (!arg.empty() && arg[0] == '-') {
      std::cerr << "Unknown option: " << arg << "\n\n";
      PrintUsage(std::cerr);
      return kExitUsage;
    } else {
      dirs.push_back(raw_args[i]);
    }
  }

  if (dirs.size() != 2) {
    if (!dirs.empty()) std::cerr << "Exactly two directories are needed.\n\n";
    PrintUsage(std::cerr);
    return kExitUsage;
  }

  std::error_code ec;
  for (fs::path& dir : dirs) {
    if (!fs::is_directory(dir, ec)) {
      std::cerr << "Not a directory: " << fix_hangul_filename::ToUtf8(dir)
                << '\n';
      return kExitUsage;
    }
    dir = fs::absolute(dir, ec).lexically_normal();
  }
  output = fs::absolute(output, ec).lexically_normal();

  std::cout << "A      : " << fix_hangul_filename::ToUtf8(dirs[0]) << '\n'
            << "B      : " << fix_hangul_filename::ToUtf8(dirs[1]) << '\n'
            << "Output : " << fix_hangul_filename::ToUtf8(output) << "\n\n";

  ProgressBar bar;
  if (show_progress) {
    std::cout << std::flush;
    options.progress = [&bar](const fix_hangul_filename::CompareProgress& p) {
      bar.Update(p);
    };
  }

  // Errors are collected and printed after the run so that they do not
  // break the progress line. They are also listed in the CSV.
  std::ostringstream log;
  fix_hangul_filename::CompareStats stats;
  const std::vector<fix_hangul_filename::CompareEntry> entries =
      fix_hangul_filename::CompareDirectories(dirs[0], dirs[1], options, log,
                                              &stats);
  if (show_progress) std::cerr << "\n\n";
  std::cerr << log.str();

  std::ofstream csv(output, std::ios::binary | std::ios::trunc);
  if (csv) fix_hangul_filename::WriteCsv(entries, csv);
  csv.close();
  if (!csv) {
    std::cerr << "Cannot write " << fix_hangul_filename::ToUtf8(output) << '\n';
    return kExitOutputError;
  }

  std::cout << "Files compared  : " << stats.files_compared << '\n'
            << "Identical       : " << stats.identical << '\n'
            << "Content differs : " << stats.content_differs << '\n'
            << "Size differs    : " << stats.size_differs << '\n'
            << "Only in A       : " << stats.only_in_a << '\n'
            << "Only in B       : " << stats.only_in_b << '\n'
            << "Type mismatch   : " << stats.type_mismatch << '\n'
            << "Errors          : " << stats.errors << '\n'
            << "\nWrote " << entries.size() << " row(s) to "
            << fix_hangul_filename::ToUtf8(output) << '\n';

  return (stats.Differences() > 0 || stats.errors > 0) ? kExitDifferent
                                                       : kExitSame;
}

}  // namespace

#ifdef _WIN32
// wmain receives arguments as UTF-16, so Hangul paths survive regardless of
// the system ANSI code page.
int wmain(int argc, wchar_t* argv[]) {
  SetConsoleOutputCP(CP_UTF8);
  std::vector<std::string> args;
  std::vector<fs::path> raw_args;
  for (int i = 1; i < argc; ++i) {
    raw_args.emplace_back(argv[i]);
    args.push_back(fix_hangul_filename::ToUtf8(raw_args.back()));
  }
  return Run(args, raw_args);
}
#else
int main(int argc, char* argv[]) {
  std::vector<std::string> args;
  std::vector<fs::path> raw_args;
  for (int i = 1; i < argc; ++i) {
    args.emplace_back(argv[i]);
    raw_args.emplace_back(argv[i]);
  }
  return Run(args, raw_args);
}
#endif
