// Copyright 2026 Playidea Lab

#include "fix_hangul_filename/hangul_composer.h"

namespace fix_hangul_filename {
namespace {

// Constants from Unicode Standard Section 3.12.
constexpr wchar_t kSBase = 0xAC00;  // First precomposed syllable.
constexpr wchar_t kLBase = 0x1100;  // First leading consonant (choseong).
constexpr wchar_t kVBase = 0x1161;  // First vowel (jungseong).
constexpr wchar_t kTBase = 0x11A7;  // One before first trailing consonant.
constexpr int kLCount = 19;
constexpr int kVCount = 21;
constexpr int kTCount = 28;  // Includes the "no trailing consonant" slot.
constexpr int kNCount = kVCount * kTCount;  // 588
constexpr int kSCount = kLCount * kNCount;  // 11172

bool IsLeading(wchar_t c) { return c >= kLBase && c < kLBase + kLCount; }

bool IsVowel(wchar_t c) { return c >= kVBase && c < kVBase + kVCount; }

// Valid trailing consonants are kTBase + 1 .. kTBase + kTCount - 1.
bool IsTrailing(wchar_t c) { return c > kTBase && c < kTBase + kTCount; }

bool IsSyllable(wchar_t c) { return c >= kSBase && c < kSBase + kSCount; }

// True for a precomposed LV syllable, i.e. one without a trailing consonant.
bool IsLvSyllable(wchar_t c) {
  return IsSyllable(c) && (c - kSBase) % kTCount == 0;
}

}  // namespace

bool IsComposableJamo(wchar_t c) {
  return IsLeading(c) || IsVowel(c) || IsTrailing(c);
}

bool NeedsHangulComposition(std::wstring_view text) {
  for (size_t i = 1; i < text.size(); ++i) {
    const wchar_t prev = text[i - 1];
    const wchar_t curr = text[i];
    if (IsLeading(prev) && IsVowel(curr)) return true;
    if (IsLvSyllable(prev) && IsTrailing(curr)) return true;
  }
  return false;
}

bool ContainsConjoiningJamo(std::wstring_view text) {
  for (const wchar_t c : text) {
    if ((c >= 0x1100 && c <= 0x11FF) || (c >= 0xA960 && c <= 0xA97F) ||
        (c >= 0xD7B0 && c <= 0xD7FF)) {
      return true;
    }
  }
  return false;
}

std::wstring ComposeHangul(std::wstring_view text) {
  std::wstring result;
  result.reserve(text.size());

  for (const wchar_t c : text) {
    if (!result.empty()) {
      const wchar_t last = result.back();

      // L + V -> LV syllable.
      if (IsLeading(last) && IsVowel(c)) {
        const int l_index = last - kLBase;
        const int v_index = c - kVBase;
        result.back() = static_cast<wchar_t>(
            kSBase + (l_index * kVCount + v_index) * kTCount);
        continue;
      }

      // LV syllable + T -> LVT syllable.
      if (IsLvSyllable(last) && IsTrailing(c)) {
        result.back() = static_cast<wchar_t>(last + (c - kTBase));
        continue;
      }
    }
    result.push_back(c);
  }
  return result;
}

}  // namespace fix_hangul_filename
