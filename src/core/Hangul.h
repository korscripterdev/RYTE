#pragma once

#include <QString>
#include <QStringList>

// Korean initial-consonant (choseong) search: typing ㅍㅇㅇㄱ finds "파일 열기",
// the way Korean apps let you search with only the first consonant of each syllable.
namespace Hangul {

// Whether a pattern character is a consonant jamo (ㄱ … ㅎ) that can stand for a syllable.
bool isChoseong(QChar c);
// Whether the pattern has any consonant jamo, so a choseong-aware match is needed.
bool hasChoseong(const QString &pattern);
// Splits double final consonants an input method may build while typing consonants
// in a row (ㄹ + ㄱ → ㄺ) back into their parts.
QString normalizePattern(const QString &pattern);
// Case-insensitive character match, where a consonant jamo also matches every
// syllable that starts with it (ㅍ matches 파, 펴, 픽 …).
bool matches(QChar pattern, QChar text);
// Substring search with matches() for each character.
bool contains(const QString &haystack, const QString &needle);

// A precomposed syllable (가 … 힣).
bool isSyllable(QChar c);
// Any Hangul: syllables or jamo (ㄱ, ㅏ …).
bool isHangul(QChar c);
bool hasHangul(const QString &text);
// Length of a postposition (조사) or copula ending a Hangul word ("파일을" → 1, "폴더에서" → 2),
// or 0. The word must keep at least one syllable.
int particleLength(const QString &word);
// Dubeolsik keyboard: Latin letters typed while meaning Korean ("dkssud" → "안녕"), and Korean
// typed while meaning English ("ㅗ디ㅣㅐ" → "hello").
QString fromQwerty(const QString &latin);
QString toQwerty(const QString &hangul);
// Whether text looks like Korean typed on the English layout (letters only, and composes to Hangul).
bool looksLikeQwertyKorean(const QString &text);
// Revised Romanization, syllable by syllable with liaison ("한국어" → "hangugeo").
QString romanize(const QString &hangul);
// Natural order for names: 가나다 for Korean, numbers by value (file2 before file10), case ignored.
int naturalCompare(const QString &a, const QString &b);
// English words for a Korean name ("사용자 이름" → {"user", "name"}); unknown words romanized.
QStringList identifierWords(const QString &korean);

} // namespace Hangul
