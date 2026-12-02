// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/hangul_composer.h"

#include <string>

#include <gtest/gtest.h>

namespace fix_hangul_filename {
namespace {

// NFD "한글" = U+1112 U+1161 U+11AB  U+1100 U+1173 U+11AF.
const std::wstring kNfdHangul = L"한글";
const std::wstring kNfcHangul = L"한글";

TEST(ComposeHangulTest, ComposesDecomposedSyllables) {
  EXPECT_EQ(ComposeHangul(kNfdHangul), kNfcHangul);
}

TEST(ComposeHangulTest, KeepsSurroundingAsciiAndExtension) {
  EXPECT_EQ(ComposeHangul(L"report_" + kNfdHangul + L".txt"),
            L"report_" + kNfcHangul + L".txt");
}

TEST(ComposeHangulTest, LeavesComposedAndAsciiUnchanged) {
  EXPECT_EQ(ComposeHangul(L"abc.txt"), L"abc.txt");
  EXPECT_EQ(ComposeHangul(kNfcHangul), kNfcHangul);
  EXPECT_EQ(ComposeHangul(L""), L"");
}

TEST(ComposeHangulTest, ComposesLvSyllableWithTrailingJamo) {
  // "하" + U+11AB (ㄴ) -> "한".
  EXPECT_EQ(ComposeHangul(L"한"), L"한");
}

TEST(ComposeHangulTest, LvtSyllableDoesNotAbsorbAnotherTrailing) {
  EXPECT_EQ(ComposeHangul(L"한ᆫ"), L"한ᆫ");
}

TEST(ComposeHangulTest, LeavesLoneJamoUnchanged) {
  EXPECT_EQ(ComposeHangul(L"ᄀ"), L"ᄀ");
  EXPECT_EQ(ComposeHangul(L"ᅡ"), L"ᅡ");
}

TEST(ComposeHangulTest, IgnoresNonHangulDecomposition) {
  // "e" + combining acute accent stays decomposed.
  EXPECT_EQ(ComposeHangul(L"é"), L"é");
}

TEST(ComposeHangulTest, HandlesBoundaryJamo) {
  // First L+V -> "가", last L+V+T -> "힣".
  EXPECT_EQ(ComposeHangul(L"가"), L"가");
  EXPECT_EQ(ComposeHangul(L"힣"), L"힣");
}

TEST(NeedsHangulCompositionTest, DetectsDecomposedText) {
  EXPECT_TRUE(NeedsHangulComposition(kNfdHangul));
  EXPECT_TRUE(NeedsHangulComposition(L"한"));
}

TEST(NeedsHangulCompositionTest, RejectsComposedOrUnrelatedText) {
  EXPECT_FALSE(NeedsHangulComposition(kNfcHangul));
  EXPECT_FALSE(NeedsHangulComposition(L"plain.txt"));
  EXPECT_FALSE(NeedsHangulComposition(L"ᄀ"));
  EXPECT_FALSE(NeedsHangulComposition(L"é"));
}

TEST(IsComposableJamoTest, ClassifiesRanges) {
  EXPECT_TRUE(IsComposableJamo(L'ᄀ'));   // First L.
  EXPECT_TRUE(IsComposableJamo(L'ᅵ'));    // Last V.
  EXPECT_TRUE(IsComposableJamo(L'ᇂ'));    // Last T.
  EXPECT_FALSE(IsComposableJamo(L'ᆧ'));   // T base, not a jamo itself.
  EXPECT_FALSE(IsComposableJamo(L'ㄱ'));  // Compatibility jamo.
  EXPECT_FALSE(IsComposableJamo(L'A'));
}

TEST(ContainsConjoiningJamoTest, DetectsLeftoverJamo) {
  EXPECT_TRUE(ContainsConjoiningJamo(L"한글\u1112"));  // Dangling L.
  EXPECT_TRUE(ContainsConjoiningJamo(kNfdHangul));
  EXPECT_TRUE(ContainsConjoiningJamo(L"\uA960"));  // Extended-A.
  EXPECT_TRUE(ContainsConjoiningJamo(L"\uD7B0"));  // Extended-B.
  EXPECT_FALSE(ContainsConjoiningJamo(kNfcHangul));
  EXPECT_FALSE(ContainsConjoiningJamo(L"\u3131"));  // Compatibility jamo.
  EXPECT_FALSE(ContainsConjoiningJamo(L"plain.txt"));
}

}  // namespace
}  // namespace fix_hangul_filename
