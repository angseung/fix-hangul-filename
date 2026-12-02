// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/name_fixer.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "fix_hangul_filename/hangul_composer.h"

namespace fix_hangul_filename {
namespace {

namespace fs = std::filesystem;

const std::wstring kNfd = L"한글";  // 한글
const std::wstring kNfc = L"한글";

void Touch(const fs::path& path) { std::ofstream(path) << "x"; }

// Builds this tree under a fresh temp directory:
//   <NFD>_dir/sub/<NFD>/<NFD>.txt
//   plain.txt
//   <NFD>_dup.txt  and  <NFC>_dup.txt   (conflict pair)
class NameFixerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
    root_ = fs::temp_directory_path() /
            (std::string("fix_hangul_filename_") + info->name());
    fs::remove_all(root_);

    nfd_dir_ = root_ / fs::path(kNfd + L"_dir");
    const fs::path nested = nfd_dir_ / L"sub" / fs::path(kNfd);
    fs::create_directories(nested);
    Touch(nested / fs::path(kNfd + L".txt"));
    Touch(root_ / L"plain.txt");
    Touch(root_ / fs::path(kNfd + L"_dup.txt"));
    Touch(root_ / fs::path(kNfc + L"_dup.txt"));
  }

  void TearDown() override {
    std::error_code ec;
    fs::remove_all(root_, ec);
  }

  FixStats Run(bool apply) {
    FixStats stats;
    FixOptions options;
    options.apply = apply;
    const auto plans = CollectRenamePlans(root_, log_, &stats);
    ExecutePlans(plans, options, log_, &stats);
    return stats;
  }

  fs::path root_;
  fs::path nfd_dir_;
  std::ostringstream log_;
};

TEST_F(NameFixerTest, CollectsAllDecomposedEntriesDeepestFirst) {
  FixStats stats;
  const auto plans = CollectRenamePlans(root_, log_, &stats);

  ASSERT_EQ(plans.size(), 4u);
  EXPECT_EQ(stats.candidates, 4);
  EXPECT_EQ(stats.scanned, 7);
  for (size_t i = 1; i < plans.size(); ++i) {
    EXPECT_GE(plans[i - 1].depth, plans[i].depth);
  }
  EXPECT_EQ(plans.front().depth, 4);  // <NFD>.txt inside the nested dirs.
}

TEST_F(NameFixerTest, DryRunChangesNothing) {
  const FixStats stats = Run(/*apply=*/false);

  EXPECT_EQ(stats.renamed, 0);
  EXPECT_EQ(stats.conflicts, 1);
  EXPECT_EQ(stats.errors, 0);
  EXPECT_TRUE(fs::exists(nfd_dir_));
  EXPECT_NE(log_.str().find("[DRY-RUN]"), std::string::npos);
}

TEST_F(NameFixerTest, DryRunPrintsFullSourceAndTargetPaths) {
  Run(/*apply=*/false);

  const fs::path nested_file =
      nfd_dir_ / L"sub" / fs::path(kNfd) / fs::path(kNfd + L".txt");
  const fs::path nested_target =
      nfd_dir_ / L"sub" / fs::path(kNfd) / fs::path(kNfc + L".txt");
  const std::string out = log_.str();
  EXPECT_NE(out.find(ToUtf8(nested_file)), std::string::npos);
  EXPECT_NE(out.find("-> " + ToUtf8(nested_target)), std::string::npos);
}

TEST_F(NameFixerTest, FixRenamesFilesAndDirectoriesAtAnyDepth) {
  const FixStats stats = Run(/*apply=*/true);

  EXPECT_EQ(stats.renamed, 3);
  EXPECT_EQ(stats.conflicts, 1);
  EXPECT_EQ(stats.errors, 0);

  const fs::path fixed_file = root_ / fs::path(kNfc + L"_dir") / L"sub" /
                              fs::path(kNfc) / fs::path(kNfc + L".txt");
  EXPECT_TRUE(fs::exists(fixed_file));
  EXPECT_FALSE(fs::exists(nfd_dir_));
  EXPECT_TRUE(fs::exists(root_ / L"plain.txt"));
}

TEST_F(NameFixerTest, ConflictingEntryIsNotOverwritten) {
  Run(/*apply=*/true);

  EXPECT_TRUE(fs::exists(root_ / fs::path(kNfd + L"_dup.txt")));
  EXPECT_TRUE(fs::exists(root_ / fs::path(kNfc + L"_dup.txt")));
  EXPECT_NE(log_.str().find("[CONFLICT]"), std::string::npos);
}

TEST_F(NameFixerTest, SecondFixRunFindsOnlyTheConflict) {
  Run(/*apply=*/true);

  FixStats stats;
  const auto plans = CollectRenamePlans(root_, log_, &stats);
  EXPECT_EQ(plans.size(), 1u);
}

TEST(NameFixerStandaloneTest, MissingRootReportsError) {
  std::ostringstream log;
  FixStats stats;
  const auto plans = CollectRenamePlans(
      fs::temp_directory_path() / "does_not_exist_xyz", log, &stats);
  EXPECT_TRUE(plans.empty());
  EXPECT_EQ(stats.errors, 1);
}

TEST(Utf16LengthTest, CountsUtf16CodeUnits) {
  EXPECT_EQ(Utf16Length(L""), 0u);
  EXPECT_EQ(Utf16Length(kNfd), 6u);
  EXPECT_EQ(Utf16Length(kNfc), 2u);
  EXPECT_EQ(Utf16Length(L"\U0001F600"), 2u);  // Surrogate pair.
}

TEST(LooksTruncatedTest, NameAtLengthLimit) {
  // 85 NFD syllables of 3 jamo each = 255 UTF-16 code units.
  std::wstring long_nfd;
  for (int i = 0; i < 85; ++i) long_nfd += L"\u1112\u1161\u11AB";
  ASSERT_EQ(Utf16Length(long_nfd), kMaxNameLength);
  EXPECT_TRUE(LooksTruncated(long_nfd, ComposeHangul(long_nfd)));

  const std::wstring shorter = long_nfd.substr(0, 252);
  EXPECT_FALSE(LooksTruncated(shorter, ComposeHangul(shorter)));
}

TEST(LooksTruncatedTest, NameCutInsideSyllable) {
  // "한글" followed by a lone leading consonant: the rest of the syllable
  // (and the extension) was cut off.
  const std::wstring cut = kNfd + L"\u1112";
  EXPECT_TRUE(LooksTruncated(cut, ComposeHangul(cut)));
  EXPECT_FALSE(LooksTruncated(kNfd + L".txt", ComposeHangul(kNfd + L".txt")));
}

// A tree with one normal NFD file and one whose name was cut off in the
// middle of a syllable (no extension, dangling jamo).
class TruncatedNameTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
    root_ = fs::temp_directory_path() /
            (std::string("fix_hangul_filename_trunc_") + info->name());
    fs::remove_all(root_);
    fs::create_directories(root_);

    normal_ = root_ / fs::path(kNfd + L".txt");
    // "한글하" + a lone leading ᄀ whose vowel was cut off.
    truncated_ = root_ / fs::path(kNfd + L"\u1112\u1161\u1100");
    Touch(normal_);
    Touch(truncated_);
  }

  void TearDown() override {
    std::error_code ec;
    fs::remove_all(root_, ec);
  }

  FixStats Run(bool apply, ConfirmFn confirm) {
    FixStats stats;
    FixOptions options;
    options.apply = apply;
    options.confirm_truncated = std::move(confirm);
    const auto plans = CollectRenamePlans(root_, log_, &stats);
    ExecutePlans(plans, options, log_, &stats);
    return stats;
  }

  fs::path root_;
  fs::path normal_;
  fs::path truncated_;
  std::ostringstream log_;
  int asked_ = 0;
};

TEST_F(TruncatedNameTest, DryRunFlagsWithoutAsking) {
  const FixStats stats = Run(/*apply=*/false, [this](const RenamePlan&) {
    ++asked_;
    return true;
  });

  EXPECT_EQ(asked_, 0);
  EXPECT_EQ(stats.candidates, 2);
  EXPECT_EQ(stats.truncated, 1);
  EXPECT_NE(log_.str().find("[TRUNCATED]"), std::string::npos);
  EXPECT_TRUE(fs::exists(truncated_));
}

TEST_F(TruncatedNameTest, AnswerNoKeepsOriginalName) {
  const FixStats stats = Run(/*apply=*/true, [this](const RenamePlan& plan) {
    ++asked_;
    EXPECT_EQ(plan.source, truncated_);
    return false;
  });

  EXPECT_EQ(asked_, 1);  // Only the truncated entry is asked about.
  EXPECT_EQ(stats.renamed, 1);
  EXPECT_EQ(stats.skipped, 1);
  EXPECT_EQ(stats.errors, 0);
  EXPECT_TRUE(fs::exists(truncated_));
  EXPECT_TRUE(fs::exists(root_ / fs::path(kNfc + L".txt")));
  EXPECT_NE(log_.str().find("[SKIPPED]"), std::string::npos);
}

TEST_F(TruncatedNameTest, AnswerYesRenames) {
  const FixStats stats = Run(/*apply=*/true, [this](const RenamePlan&) {
    ++asked_;
    return true;
  });

  EXPECT_EQ(asked_, 1);
  EXPECT_EQ(stats.renamed, 2);
  EXPECT_EQ(stats.skipped, 0);
  EXPECT_FALSE(fs::exists(truncated_));
  EXPECT_TRUE(fs::exists(root_ / fs::path(kNfc + L"\uD558\u1100")));
}

TEST_F(TruncatedNameTest, NoConfirmCallbackSkips) {
  const FixStats stats = Run(/*apply=*/true, nullptr);

  EXPECT_EQ(stats.renamed, 1);
  EXPECT_EQ(stats.skipped, 1);
  EXPECT_TRUE(fs::exists(truncated_));
}

}  // namespace
}  // namespace fix_hangul_filename
