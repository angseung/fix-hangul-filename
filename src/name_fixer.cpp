// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/name_fixer.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>

#include "fix_hangul_filename/hangul_composer.h"

namespace fix_hangul_filename {
namespace fs = std::filesystem;

namespace {

std::string ErrorText(const std::error_code& ec) {
  return ec.message() + " (code " + std::to_string(ec.value()) + ")";
}

// Prints one plan as two lines with full source and target paths:
//   [TAG]      KIND  <full source path>
//                 -> <full target path>  (note)
void PrintPlan(std::ostream& out, std::string_view tag, const RenamePlan& plan,
               std::string_view note = {}) {
  constexpr std::string_view kArrowIndent = "               -> ";
  std::string padded_tag(tag);
  padded_tag.resize(12, ' ');
  out << padded_tag << (plan.is_directory ? "DIR " : "FILE") << "  "
      << ToUtf8(plan.source) << '\n'
      << kArrowIndent << ToUtf8(plan.target);
  if (!note.empty()) out << "  (" << note << ')';
  out << '\n';
}

std::string TruncatedNote(const RenamePlan& plan) {
  const std::size_t length = Utf16Length(plan.source.filename().wstring());
  return "name may be truncated, " + std::to_string(length) + " chars";
}

}  // namespace

std::size_t Utf16Length(std::wstring_view text) {
  if constexpr (sizeof(wchar_t) == 2) {
    return text.size();  // Already UTF-16 (Windows).
  } else {
    // UTF-32: code points outside the BMP take a surrogate pair in UTF-16.
    std::size_t length = 0;
    for (const wchar_t c : text) {
      length += (static_cast<std::uint32_t>(c) > 0xFFFF) ? 2 : 1;
    }
    return length;
  }
}

bool LooksTruncated(std::wstring_view source_name,
                    std::wstring_view composed_name) {
  return Utf16Length(source_name) >= kMaxNameLength ||
         ContainsConjoiningJamo(composed_name);
}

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

      const std::wstring composed = ComposeHangul(name);
      RenamePlan plan;
      plan.source = entry.path();
      plan.target = entry.path().parent_path() / fs::path(composed);
      plan.is_directory = is_directory;
      plan.depth = it.depth() + 1;
      plan.maybe_truncated = LooksTruncated(name, composed);
      if (plan.maybe_truncated) ++stats->truncated;
      plans.push_back(std::move(plan));
    }

    it.increment(ec);
    if (ec) {
      log << "[ERROR] Traversal failed near " << ToUtf8(entry.path()) << ": "
          << ErrorText(ec) << '\n';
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

void ExecutePlans(const std::vector<RenamePlan>& plans,
                  const FixOptions& options, std::ostream& out,
                  FixStats* stats) {
  for (const RenamePlan& plan : plans) {
    // A different entry already has the composed name: never overwrite it.
    std::error_code ec;
    if (fs::exists(fs::symlink_status(plan.target, ec)) &&
        !fs::equivalent(plan.source, plan.target, ec)) {
      PrintPlan(out, "[CONFLICT]", plan, "target already exists, skipped");
      ++stats->conflicts;
      continue;
    }

    if (!options.apply) {
      if (plan.maybe_truncated) {
        PrintPlan(out, "[TRUNCATED]", plan, TruncatedNote(plan));
      } else {
        PrintPlan(out, "[DRY-RUN]", plan);
      }
      continue;
    }

    // A cut-off name stays broken after composition; let the user decide.
    if (plan.maybe_truncated) {
      PrintPlan(out, "[TRUNCATED]", plan, TruncatedNote(plan));
      out.flush();
      const bool accepted =
          options.confirm_truncated && options.confirm_truncated(plan);
      if (!accepted) {
        PrintPlan(out, "[SKIPPED]", plan, "kept original name");
        ++stats->skipped;
        continue;
      }
    }

    fs::rename(plan.source, plan.target, ec);
    if (ec) {
      PrintPlan(out, "[ERROR]", plan, ErrorText(ec));
      ++stats->errors;
      continue;
    }
    PrintPlan(out, "[RENAMED]", plan);
    ++stats->renamed;
  }
}

}  // namespace fix_hangul_filename
