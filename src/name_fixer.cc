// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/name_fixer.h"

#include <algorithm>
#include <string>
#include <system_error>

#include "fix_hangul_filename/hangul_composer.h"

namespace fix_hangul_filename {
namespace fs = std::filesystem;

namespace {

// Path relative to |root| for compact log output.
std::string Display(const fs::path& path, const fs::path& root) {
  const fs::path relative = path.lexically_relative(root);
  return ToUtf8(relative.empty() ? path : relative);
}

std::string ErrorText(const std::error_code& ec) {
  return ec.message() + " (code " + std::to_string(ec.value()) + ")";
}

}  // namespace

std::string ToUtf8(const fs::path& path) {
  const std::u8string utf8 = path.u8string();
  return std::string(utf8.begin(), utf8.end());
}

std::vector<RenamePlan> CollectRenamePlans(const fs::path& root,
                                           std::ostream& log, FixStats* stats) {
  std::vector<RenamePlan> plans;
  std::error_code ec;

  fs::recursive_directory_iterator it(
      root, fs::directory_options::skip_permission_denied, ec);
  if (ec) {
    log << "[ERROR] Cannot open " << ToUtf8(root) << ": " << ErrorText(ec)
        << '\n';
    ++stats->errors;
    return plans;
  }

  const fs::recursive_directory_iterator end;
  while (it != end) {
    const fs::directory_entry& entry = *it;
    ++stats->scanned;

    const std::wstring name = entry.path().filename().wstring();
    if (NeedsHangulComposition(name)) {
      std::error_code type_ec;
      // A symlink to a directory is renamed as a link, not descended into.
      const bool is_directory =
          !entry.is_symlink(type_ec) && entry.is_directory(type_ec);

      RenamePlan plan;
      plan.source = entry.path();
      plan.target = entry.path().parent_path() / fs::path(ComposeHangul(name));
      plan.is_directory = is_directory;
      plan.depth = it.depth() + 1;
      plans.push_back(std::move(plan));
    }

    it.increment(ec);
    if (ec) {
      log << "[ERROR] Traversal failed near " << Display(entry.path(), root)
          << ": " << ErrorText(ec) << '\n';
      ++stats->errors;
      ec.clear();
      // The iterator is unusable after an error; stop instead of looping.
      break;
    }
  }

  // Deepest entries first, so a directory is renamed only after its
  // contents have been handled using the directory's original path.
  std::stable_sort(plans.begin(), plans.end(),
                   [](const RenamePlan& a, const RenamePlan& b) {
                     return a.depth > b.depth;
                   });
  stats->candidates = static_cast<int>(plans.size());
  return plans;
}

void ExecutePlans(const std::vector<RenamePlan>& plans, const fs::path& root,
                  const FixOptions& options, std::ostream& out,
                  FixStats* stats) {
  for (const RenamePlan& plan : plans) {
    const std::string kind = plan.is_directory ? "DIR " : "FILE";
    const std::string from = Display(plan.source, root);
    const std::string to = ToUtf8(plan.target.filename());

    // A different entry already has the composed name: never overwrite it.
    std::error_code ec;
    if (fs::exists(fs::symlink_status(plan.target, ec)) &&
        !fs::equivalent(plan.source, plan.target, ec)) {
      out << "[CONFLICT] " << kind << "  " << from << "  ->  " << to
          << "  (target already exists, skipped)\n";
      ++stats->conflicts;
      continue;
    }

    if (!options.apply) {
      out << "[DRY-RUN]  " << kind << "  " << from << "  ->  " << to << '\n';
      continue;
    }

    fs::rename(plan.source, plan.target, ec);
    if (ec) {
      out << "[ERROR]    " << kind << "  " << from << "  ->  " << to << "  ("
          << ErrorText(ec) << ")\n";
      ++stats->errors;
      continue;
    }
    out << "[RENAMED]  " << kind << "  " << from << "  ->  " << to << '\n';
    ++stats->renamed;
  }
}

}  // namespace fix_hangul_filename
