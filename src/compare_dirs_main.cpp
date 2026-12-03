// Copyright 2026 Playidea Lab
//
// compare-dirs: compares every file under two directories with the same
// layout and writes the differences to a CSV file.

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "fix_hangul_filename/dir_comparer.h"
#include "fix_hangul_filename/name_fixer.h"

#ifdef _WIN32
#include <windows.h>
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

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    if (arg == "-o" || arg == "--output") {
      if (i + 1 >= args.size()) {
        std::cerr << arg << " needs a file name.\n\n";
        PrintUsage(std::cerr);
        return kExitUsage;
      }
      output = raw_args[++i];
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

  fix_hangul_filename::CompareStats stats;
  const std::vector<fix_hangul_filename::CompareEntry> entries =
      fix_hangul_filename::CompareDirectories(dirs[0], dirs[1], options,
                                              std::cerr, &stats);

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
