// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/name_fixer.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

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

}  // namespace
}  // namespace fix_hangul_filename
