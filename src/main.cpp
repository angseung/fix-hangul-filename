// Copyright 2026 Playidea Lab
//
// fix-hangul-filename: renames files and folders whose names contain decomposed
// (NFD) Hangul jamo to the composed (NFC) form. Dry run by default.

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "fix_hangul_filename/name_fixer.h"

#ifdef _WIN32
#include <windows.h>
#endif

#ifndef FIX_HANGUL_FILENAME_VERSION
#define FIX_HANGUL_FILENAME_VERSION "dev"
#endif

namespace fs = std::filesystem;

namespace {

constexpr int kExitOk = 0;
constexpr int kExitFailure = 1;
constexpr int kExitUsage = 2;

void PrintUsage(std::ostream& out) {
  out << "Usage: fix-hangul-filename [options] <directory>\n"
         "\n"
         "Recursively finds files and folders under <directory> whose names\n"
         "contain decomposed Hangul (NFD, e.g. created on macOS) and renames\n"
         "them to composed Hangul (NFC). Without --fix nothing is changed.\n"
         "\n"
         "Names that look cut off (255 chars, e.g. too long after copying\n"
         "from macOS) stay broken even after the fix, so --fix asks y/N\n"
         "before renaming each of them.\n"
         "\n"
         "Options:\n"
         "  --fix          Actually rename (default is dry run)\n"
         "  -h, --help     Show this help\n"
         "  --version      Show version\n";
}

// Asks on the console whether to rename an entry whose name may be
// truncated. Empty input or end of input (e.g. stdin not a terminal) means no.
bool AskRenameTruncated(const fix_hangul_filename::RenamePlan& /*plan*/) {
  while (true) {
    std::cout << "               Rename anyway? [y/N]: " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) {
      std::cout << '\n';
      return false;
    }
    line.erase(std::remove_if(line.begin(), line.end(),
                              [](unsigned char c) { return std::isspace(c); }),
               line.end());
    std::transform(line.begin(), line.end(), line.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (line == "y" || line == "yes") return true;
    if (line.empty() || line == "n" || line == "no") return false;
    std::cout << "               Please answer y or n.\n";
  }
}

int Run(const std::vector<std::string>& args,
        const std::vector<fs::path>& raw_args) {
  fix_hangul_filename::FixOptions options;
  options.confirm_truncated = AskRenameTruncated;
  fs::path root;
  bool has_root = false;

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    if (arg == "--fix") {
      options.apply = true;
    } else if (arg == "-h" || arg == "--help") {
      PrintUsage(std::cout);
      return kExitOk;
    } else if (arg == "--version") {
      std::cout << "fix-hangul-filename " << FIX_HANGUL_FILENAME_VERSION
                << '\n';
      return kExitOk;
    } else if (!arg.empty() && arg[0] == '-') {
      std::cerr << "Unknown option: " << arg << "\n\n";
      PrintUsage(std::cerr);
      return kExitUsage;
    } else if (has_root) {
      std::cerr << "Only one directory may be given.\n\n";
      PrintUsage(std::cerr);
      return kExitUsage;
    } else {
      root = raw_args[i];
      has_root = true;
    }
  }

  if (!has_root) {
    PrintUsage(std::cerr);
    return kExitUsage;
  }

  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    std::cerr << "Not a directory: " << fix_hangul_filename::ToUtf8(root)
              << '\n';
    return kExitUsage;
  }
  root = fs::absolute(root, ec).lexically_normal();

  std::cout << "Root : " << fix_hangul_filename::ToUtf8(root) << '\n'
            << "Mode : "
            << (options.apply ? "FIX (renaming)" : "DRY RUN (no changes)")
            << "\n\n";

  fix_hangul_filename::FixStats stats;
  const std::vector<fix_hangul_filename::RenamePlan> plans =
      fix_hangul_filename::CollectRenamePlans(root, std::cerr, &stats);
  fix_hangul_filename::ExecutePlans(plans, options, std::cout, &stats);

  std::cout << "\nScanned    : " << stats.scanned << '\n'
            << "Candidates : " << stats.candidates << '\n'
            << "Truncated  : " << stats.truncated << '\n';
  if (options.apply) {
    std::cout << "Renamed    : " << stats.renamed << '\n'
              << "Skipped    : " << stats.skipped << '\n';
  }
  std::cout << "Conflicts  : " << stats.conflicts << '\n'
            << "Errors     : " << stats.errors << '\n';
  if (!options.apply && stats.candidates > stats.conflicts) {
    std::cout << "\nDry run only. Re-run with --fix to apply.\n";
    if (stats.truncated > 0) {
      std::cout << "[TRUNCATED] entries will ask y/N before renaming.\n";
    }
  }

  return (stats.errors > 0 || stats.conflicts > 0) ? kExitFailure : kExitOk;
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
