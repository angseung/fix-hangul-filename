// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/dir_comparer.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace fix_hangul_filename {
namespace {

namespace fs = std::filesystem;

// "한글" written with escapes so the source file itself stays NFC-safe.
const std::wstring kNfd = L"한글";
const std::wstring kNfc = L"한글";

void Write(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << content;
}

class DirComparerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
    root_ = fs::temp_directory_path() /
            (std::string("compare_dirs_") + info->name());
    fs::remove_all(root_);
    a_ = root_ / "a";
    b_ = root_ / "b";
    fs::create_directories(a_);
    fs::create_directories(b_);
  }

  void TearDown() override {
    std::error_code ec;
    fs::remove_all(root_, ec);
  }

  std::vector<CompareEntry> Compare(bool include_identical = false) {
    CompareOptions options;
    options.include_identical = include_identical;
    stats_ = CompareStats();
    return CompareDirectories(a_, b_, options, log_, &stats_);
  }

  fs::path root_;
  fs::path a_;
  fs::path b_;
  CompareStats stats_;
  std::ostringstream log_;
};

TEST_F(DirComparerTest, IdenticalTreesReportNothingByDefault) {
  Write(a_ / "x.txt", "same");
  Write(b_ / "x.txt", "same");
  Write(a_ / "sub" / "y.bin", "data");
  Write(b_ / "sub" / "y.bin", "data");

  EXPECT_TRUE(Compare().empty());
  EXPECT_EQ(stats_.files_compared, 2);
  EXPECT_EQ(stats_.identical, 2);
  EXPECT_EQ(stats_.Differences(), 0);
  EXPECT_EQ(stats_.errors, 0);
}

TEST_F(DirComparerTest, IncludeIdenticalListsIdenticalFiles) {
  Write(a_ / "x.txt", "same");
  Write(b_ / "x.txt", "same");

  const auto entries = Compare(/*include_identical=*/true);
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].status, CompareStatus::kIdentical);
  EXPECT_EQ(entries[0].relative_path, fs::path("x.txt"));
}

TEST_F(DirComparerTest, SameSizeDifferentContentReportsFirstOffset) {
  Write(a_ / "x.txt", "abcdef");
  Write(b_ / "x.txt", "abcXef");

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].status, CompareStatus::kContentDiffers);
  ASSERT_TRUE(entries[0].first_diff_offset.has_value());
  EXPECT_EQ(*entries[0].first_diff_offset, 3u);
  EXPECT_EQ(entries[0].a.path, a_ / "x.txt");
  EXPECT_EQ(entries[0].b.path, b_ / "x.txt");
  EXPECT_EQ(stats_.content_differs, 1);
}

TEST_F(DirComparerTest, DifferentSizeIsReportedWithoutReading) {
  Write(a_ / "x.txt", "short");
  Write(b_ / "x.txt", "much longer");

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].status, CompareStatus::kSizeDiffers);
  EXPECT_EQ(entries[0].a.size, 5u);
  EXPECT_EQ(entries[0].b.size, 11u);
  EXPECT_FALSE(entries[0].first_diff_offset.has_value());
}

TEST_F(DirComparerTest, OneSidedDirectoryIsReportedOnce) {
  Write(a_ / "only_a.txt", "a");
  Write(b_ / "only_b.txt", "b");
  Write(a_ / "gone" / "deep" / "1.txt", "1");
  Write(a_ / "gone" / "2.txt", "2");

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 3u);
  EXPECT_EQ(entries[0].relative_path, fs::path("gone"));
  EXPECT_EQ(entries[0].status, CompareStatus::kOnlyInA);
  EXPECT_EQ(entries[0].a.kind, EntryKind::kDirectory);
  EXPECT_EQ(entries[1].relative_path, fs::path("only_a.txt"));
  EXPECT_EQ(entries[1].status, CompareStatus::kOnlyInA);
  EXPECT_EQ(entries[2].relative_path, fs::path("only_b.txt"));
  EXPECT_EQ(entries[2].status, CompareStatus::kOnlyInB);
  EXPECT_EQ(stats_.only_in_a, 2);
  EXPECT_EQ(stats_.only_in_b, 1);
}

TEST_F(DirComparerTest, FileVersusDirectoryIsTypeMismatch) {
  Write(a_ / "item", "file");
  Write(b_ / "item" / "child.txt", "child");
  Write(a_ / "item2.txt", "next");
  Write(b_ / "item2.txt", "next");

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 1u);  // The directory's contents are not listed.
  EXPECT_EQ(entries[0].status, CompareStatus::kTypeMismatch);
  EXPECT_EQ(entries[0].a.kind, EntryKind::kFile);
  EXPECT_EQ(entries[0].b.kind, EntryKind::kDirectory);
  EXPECT_EQ(stats_.identical, 1);
}

TEST_F(DirComparerTest, NfdNamesPairWithNfcNames) {
  Write(a_ / fs::path(kNfc) / fs::path(kNfc + L".txt"), "same");
  Write(b_ / fs::path(kNfd) / fs::path(kNfd + L".txt"), "diff");

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].status, CompareStatus::kContentDiffers);
  EXPECT_TRUE(entries[0].name_normalized);
  EXPECT_EQ(entries[0].relative_path,
            fs::path(kNfc) / fs::path(kNfc + L".txt"));
  // The real paths keep their original form.
  EXPECT_EQ(entries[0].b.path, b_ / fs::path(kNfd) / fs::path(kNfd + L".txt"));
}

TEST_F(DirComparerTest, SameFormOnBothSidesIsNotNormalized) {
  // NFD vs NFD and NFC vs NFC pair as usual, without the normalized flag.
  Write(a_ / fs::path(kNfd) / fs::path(kNfd + L".txt"), "1");
  Write(b_ / fs::path(kNfd) / fs::path(kNfd + L".txt"), "2");
  Write(a_ / fs::path(kNfc + L".txt"), "3");
  Write(b_ / fs::path(kNfc + L".txt"), "4");

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 2u);
  for (const auto& entry : entries) {
    EXPECT_EQ(entry.status, CompareStatus::kContentDiffers);
    EXPECT_FALSE(entry.name_normalized);
  }
  EXPECT_EQ(stats_.only_in_a + stats_.only_in_b, 0);
}

TEST_F(DirComparerTest, NamesCollidingAfterCompositionAreErrors) {
  Write(a_ / fs::path(kNfc + L".txt"), "1");
  Write(a_ / fs::path(kNfd + L".txt"), "2");
  Write(b_ / fs::path(kNfc + L".txt"), "1");

  const auto entries = Compare();
  int errors = 0;
  for (const auto& entry : entries) {
    if (entry.status == CompareStatus::kError) ++errors;
  }
  EXPECT_EQ(errors, 1);
  EXPECT_EQ(stats_.errors, 1);
}

TEST_F(DirComparerTest, NewerSideAndTimeDifference) {
  Write(a_ / "x.txt", "old");
  Write(b_ / "x.txt", "new!");
  const auto base = fs::last_write_time(a_ / "x.txt");
  fs::last_write_time(b_ / "x.txt", base + std::chrono::seconds(90));

  const auto entries = Compare();
  ASSERT_EQ(entries.size(), 1u);
  std::ostringstream csv;
  WriteCsv(entries, csv);
  const std::string text = csv.str();
  EXPECT_NE(text.find(",3,4,1,"), std::string::npos) << text;
  EXPECT_NE(text.find(",b,90.000,"), std::string::npos) << text;
}

TEST_F(DirComparerTest, ReportsProgressWithTotals) {
  Write(a_ / "same.bin", std::string(300, 's'));
  Write(b_ / "same.bin", std::string(300, 's'));
  Write(a_ / "diff.bin", std::string(200, 'd'));
  Write(b_ / "diff.bin", "x" + std::string(199, 'd'));
  Write(a_ / "size.bin", "short");
  Write(b_ / "size.bin", "longer");
  Write(a_ / "only_a.txt", "a");

  std::vector<CompareProgress> updates;
  CompareOptions options;
  options.buffer_size = 64;
  options.progress = [&updates](const CompareProgress& progress) {
    updates.push_back(progress);
  };
  CompareDirectories(a_, b_, options, log_, &stats_);

  ASSERT_FALSE(updates.empty());
  EXPECT_EQ(updates.front().phase, ProgressPhase::kScanningA);
  const CompareProgress& last = updates.back();
  EXPECT_EQ(last.phase, ProgressPhase::kDone);
  EXPECT_EQ(last.files_total, 3);
  EXPECT_EQ(last.files_done, 3);
  EXPECT_EQ(last.bytes_total, 500u);  // Same-size pairs only.
  EXPECT_EQ(last.bytes_done, 500u);   // Including the unread rest of diff.bin.

  bool saw_b = false;
  bool saw_compare = false;
  std::uintmax_t previous_bytes = 0;
  for (const CompareProgress& p : updates) {
    saw_b |= p.phase == ProgressPhase::kScanningB;
    if (p.phase == ProgressPhase::kComparing) {
      saw_compare = true;
      EXPECT_GE(p.bytes_done, previous_bytes);
      previous_bytes = p.bytes_done;
    }
  }
  EXPECT_TRUE(saw_b);
  EXPECT_TRUE(saw_compare);
}

TEST(CompareFileContentsTest, FindsDifferenceAcrossChunks) {
  const fs::path dir = fs::temp_directory_path() / "compare_dirs_chunks";
  fs::remove_all(dir);
  std::string content(1000, 'z');
  Write(dir / "a.bin", content);
  content[777] = 'y';
  Write(dir / "b.bin", content);

  const auto result =
      CompareFileContents(dir / "a.bin", dir / "b.bin", /*buffer_size=*/64);
  EXPECT_FALSE(result.identical);
  ASSERT_TRUE(result.first_diff_offset.has_value());
  EXPECT_EQ(*result.first_diff_offset, 777u);

  const auto same =
      CompareFileContents(dir / "a.bin", dir / "a.bin", /*buffer_size=*/64);
  EXPECT_TRUE(same.identical);
  EXPECT_TRUE(same.error.empty());

  const auto missing =
      CompareFileContents(dir / "a.bin", dir / "none.bin", /*buffer_size=*/64);
  EXPECT_FALSE(missing.error.empty());
  fs::remove_all(dir);
}

TEST(CsvTest, EscapesOnlyWhenNeeded) {
  EXPECT_EQ(EscapeCsvField("plain"), "plain");
  EXPECT_EQ(EscapeCsvField("a,b"), "\"a,b\"");
  EXPECT_EQ(EscapeCsvField("say \"hi\""), "\"say \"\"hi\"\"\"");
  EXPECT_EQ(EscapeCsvField("two\nlines"), "\"two\nlines\"");
}

TEST(CsvTest, WritesBomHeaderAndCrlf) {
  CompareEntry entry;
  entry.status = CompareStatus::kSizeDiffers;
  entry.relative_path = "x.txt";
  entry.a.path = "/a/x.txt";
  entry.a.kind = EntryKind::kFile;
  entry.a.size = 10;
  entry.b.path = "/b/x.txt";
  entry.b.kind = EntryKind::kFile;
  entry.b.size = 4;

  std::ostringstream out;
  WriteCsv({entry}, out);
  const std::string text = out.str();
  ASSERT_GE(text.size(), 3u);
  EXPECT_EQ(text.substr(0, 3), "\xEF\xBB\xBF");
  EXPECT_NE(text.find("status,kind,relative_path,a_path,b_path,a_size,b_size,"
                      "size_diff,a_mtime,b_mtime,newer,mtime_diff_sec,"
                      "first_diff_offset,name_normalized,error\r\n"),
            std::string::npos);
  EXPECT_NE(text.find("size_differs,file,x.txt,/a/x.txt,/b/x.txt,10,4,-6,"),
            std::string::npos)
      << text;
}

TEST(FormatLocalTimeTest, IsIso8601WithOffset) {
  const std::string text = FormatLocalTime(fs::file_time_type::clock::now());
  EXPECT_TRUE(std::regex_match(
      text,
      std::regex(R"(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}[+-]\d{2}:\d{2})")))
      << text;
}

}  // namespace
}  // namespace fix_hangul_filename
