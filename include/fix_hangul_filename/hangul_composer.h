// Copyright 2026 Playidea Lab
//
// Composition of decomposed (NFD) Hangul conjoining jamo into precomposed
// Hangul syllables (NFC), following the algorithm in Unicode Standard
// Section 3.12 "Conjoining Jamo Behavior".

#ifndef FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_HANGUL_COMPOSER_H_
#define FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_HANGUL_COMPOSER_H_

#include <string>
#include <string_view>

namespace fix_hangul_filename {

// Returns true if |c| is a modern Hangul conjoining jamo that can take part
// in syllable composition (leading consonant, vowel or trailing consonant).
bool IsComposableJamo(wchar_t c);

// Returns true if |text| contains at least one jamo sequence that would be
// changed by ComposeHangul().
bool NeedsHangulComposition(std::wstring_view text);

// Returns true if |text| contains any Hangul conjoining jamo (U+1100-U+11FF,
// U+A960-U+A97F, U+D7B0-U+D7FF). After ComposeHangul() such a leftover jamo
// means an incomplete syllable, e.g. a name cut off in the middle of one.
bool ContainsConjoiningJamo(std::wstring_view text);

// Composes every decomposed Hangul sequence in |text| into precomposed
// syllables and returns the result. Characters that are not part of a
// composable Hangul sequence are copied unchanged, so non-Hangul NFD text
// (e.g. Latin letters with combining accents) is left as it is.
//
// All Hangul jamo and syllables live in the BMP, so this works for both
// UTF-16 (Windows) and UTF-32 (POSIX) wchar_t strings.
std::wstring ComposeHangul(std::wstring_view text);

}  // namespace fix_hangul_filename

#endif  // FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_HANGUL_COMPOSER_H_
