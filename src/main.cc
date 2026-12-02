// Copyright 2026 Playidea Lab
//
// hangul_nfc_fix: renames files and folders whose names contain decomposed
// (NFD) Hangul jamo to the composed (NFC) form. Dry run by default.

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "hangul_nfc_fix/name_fixer.h"

#ifdef _WIN32
#include <windows.h>
#endif

#ifndef HANGUL_NFC_FIX_VERSION
#define HANGUL_NFC_FIX_VERSION "dev"
#endif

namespace fs = std::filesystem;

namespace {

constexpr int kExitOk = 0;
constexpr int kExitFailure = 1;
constexpr int kExitUsage = 2;

void PrintUsage(std::ostream& out) {
  out << "Usage: hangul_nfc_fix [options] <directory>\n"
         "\n"
         "Recursively finds files and folders under <directory> whose names\n"
         "contain decomposed Hangul (NFD, e.g. created on macOS) and renames\n"
         "them to composed Hangul (NFC). Without --fix nothing is changed.\n"
         "\n"
         "Options:\n"
         "  --fix          Actually rename (default is dry run)\n"
         "  -h, --help     Show this help\n"
         "  --version      Show version\n";
}

int Run(const std::vector<std::string>& args,
        const std::vector<fs::path>& raw_args) {
  hangul_nfc_fix::FixOptions options;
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
      std::cout << "hangul_nfc_fix " << HANGUL_NFC_FIX_VERSION << '\n';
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
    std::cerr << "Not a directory: " << hangul_nfc_fix::ToUtf8(root) << '\n';
    return kExitUsage;
  }
  root = fs::absolute(root, ec).lexically_normal();

  std::cout << "Root : " << hangul_nfc_fix::ToUtf8(root) << '\n'
            << "Mode : "
            << (options.apply ? "FIX (renaming)" : "DRY RUN (no changes)")
            << "\n\n";

  hangul_nfc_fix::FixStats stats;
  const std::vector<hangul_nfc_fix::RenamePlan> plans =
      hangul_nfc_fix::CollectRenamePlans(root, std::cerr, &stats);
  hangul_nfc_fix::ExecutePlans(plans, root, options, std::cout, &stats);

  std::cout << "\nScanned    : " << stats.scanned << '\n'
            << "Candidates : " << stats.candidates << '\n';
  if (options.apply) std::cout << "Renamed    : " << stats.renamed << '\n';
  std::cout << "Conflicts  : " << stats.conflicts << '\n'
            << "Errors     : " << stats.errors << '\n';
  if (!options.apply && stats.candidates > stats.conflicts) {
    std::cout << "\nDry run only. Re-run with --fix to apply.\n";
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
    args.push_back(hangul_nfc_fix::ToUtf8(raw_args.back()));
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
