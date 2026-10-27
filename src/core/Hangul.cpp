#include "core/Hangul.h"

#include <QCollator>
#include <QHash>
#include <QRegularExpression>

namespace Hangul {

namespace {

// The 19 initial consonants of precomposed syllables, as compatibility jamo (what an IME types).
const char16_t kInitials[19] = {
	u'ㄱ', u'ㄲ', u'ㄴ', u'ㄷ', u'ㄸ', u'ㄹ', u'ㅁ', u'ㅂ', u'ㅃ', u'ㅅ', u'ㅆ', u'ㅇ', u'ㅈ', u'ㅉ', u'ㅊ', u'ㅋ', u'ㅌ', u'ㅍ', u'ㅎ',
};

constexpr char16_t kFirstSyllable = 0xAC00; // 가
constexpr char16_t kLastSyllable = 0xD7A3;  // 힣

QChar initialOf(QChar syllable)
{
	const char16_t c = syllable.unicode();
	if (c < kFirstSyllable || c > kLastSyllable) {
		return {};
	}
	return QChar(kInitials[(c - kFirstSyllable) / (21 * 28)]);
}

} // namespace

bool isChoseong(QChar c)
{
	for (char16_t i : kInitials) {
		if (c.unicode() == i) {
			return true;
		}
	}
	return false;
}

bool hasChoseong(const QString &pattern)
{
	for (const QChar c : pattern) {
		if (isChoseong(c)) {
			return true;
		}
	}
	return false;
}

QString normalizePattern(const QString &pattern)
{
	// Double final consonants that are not initials themselves.
	static const struct {
		char16_t cluster;
		char16_t first;
		char16_t second;
	} kClusters[] = {
		{ u'ㄳ', u'ㄱ', u'ㅅ' }, { u'ㄵ', u'ㄴ', u'ㅈ' }, { u'ㄶ', u'ㄴ', u'ㅎ' }, { u'ㄺ', u'ㄹ', u'ㄱ' },
		{ u'ㄻ', u'ㄹ', u'ㅁ' }, { u'ㄼ', u'ㄹ', u'ㅂ' }, { u'ㄽ', u'ㄹ', u'ㅅ' }, { u'ㄾ', u'ㄹ', u'ㅌ' },
		{ u'ㄿ', u'ㄹ', u'ㅍ' }, { u'ㅀ', u'ㄹ', u'ㅎ' }, { u'ㅄ', u'ㅂ', u'ㅅ' },
	};
	QString out;
	out.reserve(pattern.size());
	for (const QChar c : pattern) {
		bool split = false;
		for (const auto &k : kClusters) {
			if (c.unicode() == k.cluster) {
				out += QChar(k.first);
				out += QChar(k.second);
				split = true;
				break;
			}
		}
		if (!split) {
			out += c;
		}
	}
	return out;
}

bool matches(QChar pattern, QChar text)
{
	if (pattern.toLower() == text.toLower()) {
		return true;
	}
	return isChoseong(pattern) && initialOf(text) == pattern;
}

bool contains(const QString &haystack, const QString &needle)
{
	if (!hasChoseong(needle)) {
		return haystack.contains(needle, Qt::CaseInsensitive);
	}
	// Spaces between words don't count: ㅍㅇㅇㄱ finds "파일 열기".
	const QString pattern = normalizePattern(needle).remove(QLatin1Char(' '));
	if (pattern.isEmpty()) {
		return true;
	}
	for (qsizetype start = 0; start < haystack.size(); ++start) {
		qsizetype i = 0;
		qsizetype j = start;
		while (i < pattern.size() && j < haystack.size()) {
			if (i > 0 && haystack[j].isSpace()) {
				++j;
				continue;
			}
			if (!matches(pattern[i], haystack[j])) {
				break;
			}
			++i;
			++j;
		}
		if (i == pattern.size()) {
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// Particles
// ---------------------------------------------------------------------------

bool isSyllable(QChar c)
{
	return c.unicode() >= kFirstSyllable && c.unicode() <= kLastSyllable;
}

bool isHangul(QChar c)
{
	const char16_t u = c.unicode();
	return isSyllable(c) || (u >= 0x3131 && u <= 0x318E) || (u >= 0x1100 && u <= 0x11FF);
}

bool hasHangul(const QString &text)
{
	for (const QChar c : text) {
		if (isHangul(c)) {
			return true;
		}
	}
	return false;
}

int particleLength(const QString &word)
{
	// Longest first. Endings that are often part of a noun (이, 나, 도, 가) need a longer stem.
	static const QStringList particles = {
		QStringLiteral("으로부터"), QStringLiteral("에서부터"), QStringLiteral("이라고"), QStringLiteral("으로는"), QStringLiteral("에서는"), QStringLiteral("에게서"),
		QStringLiteral("까지는"), QStringLiteral("부터는"), QStringLiteral("입니다"), QStringLiteral("이에요"), QStringLiteral("에서"), QStringLiteral("에게"),
		QStringLiteral("한테"), QStringLiteral("으로"), QStringLiteral("까지"), QStringLiteral("부터"), QStringLiteral("보다"), QStringLiteral("처럼"),
		QStringLiteral("마다"), QStringLiteral("이나"), QStringLiteral("이랑"), QStringLiteral("하고"), QStringLiteral("에도"), QStringLiteral("에는"),
		QStringLiteral("로는"), QStringLiteral("조차"), QStringLiteral("마저"), QStringLiteral("밖에"), QStringLiteral("대로"), QStringLiteral("이다"),
		QStringLiteral("예요"), QStringLiteral("라고"), QStringLiteral("은"), QStringLiteral("는"), QStringLiteral("을"), QStringLiteral("를"),
		QStringLiteral("의"), QStringLiteral("에"), QStringLiteral("께"), QStringLiteral("와"), QStringLiteral("과"), QStringLiteral("로"),
		QStringLiteral("만"), QStringLiteral("랑"), QStringLiteral("뿐"), QStringLiteral("이"), QStringLiteral("가"), QStringLiteral("도"), QStringLiteral("나"),
	};
	static const QStringList needLongStem = { QStringLiteral("이"), QStringLiteral("가"), QStringLiteral("도"), QStringLiteral("나"), QStringLiteral("만") };
	for (const QString &p : particles) {
		if (word.size() > p.size() && word.endsWith(p)) {
			const qsizetype stem = word.size() - p.size();
			if (needLongStem.contains(p) && stem < 2) {
				continue;
			}
			bool allSyllables = true;
			for (qsizetype i = 0; i < word.size(); ++i) {
				allSyllables &= isSyllable(word[i]);
			}
			return allSyllables ? int(p.size()) : 0;
		}
	}
	return 0;
}

// ---------------------------------------------------------------------------
// Dubeolsik keyboard conversion
// ---------------------------------------------------------------------------

namespace {

const char16_t kMedials[21] = { u'ㅏ', u'ㅐ', u'ㅑ', u'ㅒ', u'ㅓ', u'ㅔ', u'ㅕ', u'ㅖ', u'ㅗ', u'ㅘ', u'ㅙ', u'ㅚ', u'ㅛ', u'ㅜ', u'ㅝ', u'ㅞ', u'ㅟ', u'ㅠ', u'ㅡ', u'ㅢ', u'ㅣ' };
const char16_t kFinals[28] = { 0, u'ㄱ', u'ㄲ', u'ㄳ', u'ㄴ', u'ㄵ', u'ㄶ', u'ㄷ', u'ㄹ', u'ㄺ', u'ㄻ', u'ㄼ', u'ㄽ', u'ㄾ', u'ㄿ', u'ㅀ', u'ㅁ', u'ㅂ', u'ㅄ', u'ㅅ', u'ㅆ', u'ㅇ', u'ㅈ', u'ㅊ', u'ㅋ', u'ㅌ', u'ㅍ', u'ㅎ' };

struct Pair
{
	char16_t a;
	char16_t b;
	char16_t joined;
};
const Pair kVowelPairs[] = { { u'ㅗ', u'ㅏ', u'ㅘ' }, { u'ㅗ', u'ㅐ', u'ㅙ' }, { u'ㅗ', u'ㅣ', u'ㅚ' }, { u'ㅜ', u'ㅓ', u'ㅝ' }, { u'ㅜ', u'ㅔ', u'ㅞ' }, { u'ㅜ', u'ㅣ', u'ㅟ' }, { u'ㅡ', u'ㅣ', u'ㅢ' } };
const Pair kFinalPairs[] = { { u'ㄱ', u'ㅅ', u'ㄳ' }, { u'ㄴ', u'ㅈ', u'ㄵ' }, { u'ㄴ', u'ㅎ', u'ㄶ' }, { u'ㄹ', u'ㄱ', u'ㄺ' }, { u'ㄹ', u'ㅁ', u'ㄻ' }, { u'ㄹ', u'ㅂ', u'ㄼ' },
	{ u'ㄹ', u'ㅅ', u'ㄽ' }, { u'ㄹ', u'ㅌ', u'ㄾ' }, { u'ㄹ', u'ㅍ', u'ㄿ' }, { u'ㄹ', u'ㅎ', u'ㅀ' }, { u'ㅂ', u'ㅅ', u'ㅄ' } };

// QWERTY key -> compatibility jamo on the Korean (dubeolsik) layout.
char16_t jamoForKey(QChar key)
{
	static const QHash<QChar, char16_t> map = [] {
		QHash<QChar, char16_t> m;
		const char *lower = "qwertyuiopasdfghjklzxcvbnm";
		const char16_t jamo[] = { u'ㅂ', u'ㅈ', u'ㄷ', u'ㄱ', u'ㅅ', u'ㅛ', u'ㅕ', u'ㅑ', u'ㅐ', u'ㅔ', u'ㅁ', u'ㄴ', u'ㅇ', u'ㄹ', u'ㅎ', u'ㅗ', u'ㅓ', u'ㅏ', u'ㅣ', u'ㅋ', u'ㅌ', u'ㅊ', u'ㅍ', u'ㅠ', u'ㅜ', u'ㅡ' };
		for (int i = 0; lower[i]; ++i) {
			m.insert(QLatin1Char(lower[i]), jamo[i]);
			m.insert(QLatin1Char(char(lower[i] - 'a' + 'A')), jamo[i]);
		}
		m.insert(QLatin1Char('Q'), u'ㅃ');
		m.insert(QLatin1Char('W'), u'ㅉ');
		m.insert(QLatin1Char('E'), u'ㄸ');
		m.insert(QLatin1Char('R'), u'ㄲ');
		m.insert(QLatin1Char('T'), u'ㅆ');
		m.insert(QLatin1Char('O'), u'ㅒ');
		m.insert(QLatin1Char('P'), u'ㅖ');
		return m;
	}();
	return map.value(key, 0);
}

QString keysForJamo(char16_t jamo)
{
	static const QHash<char16_t, QString> map = [] {
		QHash<char16_t, QString> m;
		const char *keys = "qwertyuiopasdfghjklzxcvbnmQWERTOP";
		for (int i = 0; keys[i]; ++i) {
			const QChar k = QLatin1Char(keys[i]);
			const char16_t j = jamoForKey(k);
			if (!m.contains(j)) {
				m.insert(j, QString(k));
			}
		}
		for (const Pair &p : kVowelPairs) {
			m.insert(p.joined, m.value(p.a) + m.value(p.b));
		}
		for (const Pair &p : kFinalPairs) {
			m.insert(p.joined, m.value(p.a) + m.value(p.b));
		}
		return m;
	}();
	return map.value(jamo);
}

bool isVowelJamo(char16_t j)
{
	return j >= u'ㅏ' && j <= u'ㅣ';
}

int initialIndex(char16_t j)
{
	for (int i = 0; i < 19; ++i) {
		if (kInitials[i] == j) {
			return i;
		}
	}
	return -1;
}

int medialIndex(char16_t j)
{
	for (int i = 0; i < 21; ++i) {
		if (kMedials[i] == j) {
			return i;
		}
	}
	return -1;
}

int finalIndex(char16_t j)
{
	for (int i = 1; i < 28; ++i) {
		if (kFinals[i] == j) {
			return i;
		}
	}
	return -1;
}

char16_t join(const Pair *pairs, int count, char16_t a, char16_t b)
{
	for (int i = 0; i < count; ++i) {
		if (pairs[i].a == a && pairs[i].b == b) {
			return pairs[i].joined;
		}
	}
	return 0;
}

const Pair *splitFinal(char16_t f)
{
	for (const Pair &p : kFinalPairs) {
		if (p.joined == f) {
			return &p;
		}
	}
	return nullptr;
}

} // namespace

QString fromQwerty(const QString &latin)
{
	QString out;
	char16_t cho = 0;
	char16_t jung = 0;
	char16_t jong = 0;
	const auto flush = [&] {
		if (cho && jung) {
			const int f = jong ? finalIndex(jong) : 0;
			out += QChar(char16_t(kFirstSyllable + (initialIndex(cho) * 21 + medialIndex(jung)) * 28 + qMax(0, f)));
		} else {
			if (cho) {
				out += QChar(cho);
			}
			if (jung) {
				out += QChar(jung);
			}
		}
		cho = jung = jong = 0;
	};
	for (const QChar ch : latin) {
		const char16_t j = jamoForKey(ch);
		if (!j) {
			flush();
			out += ch;
			continue;
		}
		if (!isVowelJamo(j)) {
			if (cho && jung && !jong) {
				if (finalIndex(j) > 0) {
					jong = j;
				} else {
					flush();
					cho = j;
				}
			} else if (cho && jung && jong) {
				if (const char16_t joined = join(kFinalPairs, 11, jong, j)) {
					jong = joined;
				} else {
					flush();
					cho = j;
				}
			} else {
				flush();
				cho = j;
			}
			continue;
		}
		// A vowel.
		if (jong) {
			// The last consonant starts the next syllable (닭이 → 닭 + 이 typed as ekfrdl).
			char16_t next = jong;
			if (const Pair *p = splitFinal(jong)) {
				jong = p->a;
				next = p->b;
			} else {
				jong = 0;
			}
			if (initialIndex(next) < 0) {
				// ㄳ-like leftovers that cannot start a syllable stay as they are.
				flush();
				out += QChar(next);
				jung = j;
				continue;
			}
			flush();
			cho = next;
			jung = j;
		} else if (jung) {
			if (const char16_t joined = join(kVowelPairs, 7, jung, j)) {
				jung = joined;
			} else {
				flush();
				jung = j;
			}
		} else {
			jung = j;
		}
	}
	flush();
	return out;
}

QString toQwerty(const QString &hangul)
{
	QString out;
	for (const QChar ch : hangul) {
		const char16_t u = ch.unicode();
		if (isSyllable(ch)) {
			const int index = u - kFirstSyllable;
			out += keysForJamo(kInitials[index / (21 * 28)]);
			out += keysForJamo(kMedials[(index / 28) % 21]);
			if (index % 28) {
				out += keysForJamo(kFinals[index % 28]);
			}
		} else if (u >= 0x3131 && u <= 0x3163 && !keysForJamo(u).isEmpty()) {
			out += keysForJamo(u);
		} else {
			out += ch;
		}
	}
	return out;
}

bool looksLikeQwertyKorean(const QString &text)
{
	static const QRegularExpression letters(QStringLiteral("^[A-Za-z ]+$"));
	if (!letters.match(text).hasMatch()) {
		return false;
	}
	const QString converted = fromQwerty(text);
	int syllables = 0;
	int jamo = 0;
	for (const QChar c : converted) {
		if (isSyllable(c)) {
			++syllables;
		} else if (isHangul(c)) {
			++jamo;
		}
	}
	return syllables > 0 && jamo <= syllables / 2;
}

int naturalCompare(const QString &a, const QString &b)
{
	thread_local QCollator collator = [] {
		QCollator c(QLocale(QLocale::English, QLocale::UnitedStates)); // Latin first, then Hangul in 가나다 order
		c.setNumericMode(true);
		c.setCaseSensitivity(Qt::CaseInsensitive);
		return c;
	}();
	const int result = collator.compare(a.normalized(QString::NormalizationForm_C), b.normalized(QString::NormalizationForm_C));
	return result != 0 ? result : QString::compare(a, b);
}

// ---------------------------------------------------------------------------
// Romanization and identifiers
// ---------------------------------------------------------------------------

QString romanize(const QString &hangul)
{
	static const char *const initials[19] = { "g", "kk", "n", "d", "tt", "r", "m", "b", "pp", "s", "ss", "", "j", "jj", "ch", "k", "t", "p", "h" };
	static const char *const medials[21] = { "a", "ae", "ya", "yae", "eo", "e", "yeo", "ye", "o", "wa", "wae", "oe", "yo", "u", "wo", "we", "wi", "yu", "eu", "ui", "i" };
	static const char *const finals[28] = { "", "k", "k", "k", "n", "n", "n", "t", "l", "k", "m", "l", "l", "l", "p", "l", "m", "p", "p", "t", "t", "ng", "t", "t", "k", "t", "p", "t" };
	// A final followed by ㅇ moves over (liaison): its sound as an initial.
	static const char *const carried[28] = { "", "g", "kk", "ks", "n", "nj", "n", "d", "r", "lg", "lm", "lb", "ls", "lt", "lp", "r", "m", "b", "bs", "s", "ss", "ng", "j", "ch", "k", "t", "p", "" };
	QString out;
	for (qsizetype i = 0; i < hangul.size(); ++i) {
		const QChar ch = hangul[i];
		if (!isSyllable(ch)) {
			out += ch;
			continue;
		}
		const int index = ch.unicode() - kFirstSyllable;
		const int cho = index / (21 * 28);
		const int jung = (index / 28) % 21;
		int jong = index % 28;
		QString initial = QString::fromLatin1(initials[cho]);
		if (cho == 5 && (i == 0 || !isSyllable(hangul[i - 1]))) {
			initial = QStringLiteral("r"); // word-initial ㄹ
		}
		if (cho == 11 && i > 0 && isSyllable(hangul[i - 1])) {
			const int prevFinal = (hangul[i - 1].unicode() - kFirstSyllable) % 28;
			if (prevFinal && prevFinal != 21) {
				initial = QString(); // already carried by the previous syllable
			}
		}
		out += initial;
		out += QLatin1String(medials[jung]);
		const bool nextIsVowelStart = i + 1 < hangul.size() && isSyllable(hangul[i + 1]) && (hangul[i + 1].unicode() - kFirstSyllable) / (21 * 28) == 11;
		if (jong) {
			out += QLatin1String(nextIsVowelStart && jong != 21 ? carried[jong] : finals[jong]);
		}
	}
	return out;
}

QStringList identifierWords(const QString &korean)
{
	// Common words in program names; longer entries are tried first.
	static const QHash<QString, QString> dictionary = [] {
		QHash<QString, QString> d;
		const char *const pairs[] = {
			"사용자", "user", "이름", "name", "목록", "list", "리스트", "list", "개수", "count", "갯수", "count", "번호", "number", "날짜", "date", "시간", "time",
			"주소", "address", "전화번호", "phone number", "전화", "phone", "비밀번호", "password", "암호", "password", "아이디", "id", "상품", "product",
			"제품", "product", "가격", "price", "합계", "total", "총액", "total amount", "주문", "order", "결제", "payment", "장바구니", "cart", "회원", "member",
			"게시글", "post", "게시판", "board", "댓글", "comment", "파일", "file", "경로", "path", "폴더", "folder", "설정", "settings", "환경설정", "config",
			"값", "value", "결과", "result", "데이터", "data", "정보", "info", "상태", "status", "오류", "error", "에러", "error", "메시지", "message",
			"버튼", "button", "화면", "screen", "페이지", "page", "크기", "size", "길이", "length", "너비", "width", "폭", "width", "높이", "height",
			"색", "color", "색상", "color", "위치", "position", "좌표", "coordinate", "시작", "start", "끝", "end", "종료", "end", "최대", "max", "최소", "min",
			"평균", "average", "합", "sum", "학생", "student", "점수", "score", "성적", "grade", "나이", "age", "생성", "create", "만들기", "create",
			"삭제", "delete", "지우기", "delete", "수정", "update", "변경", "change", "조회", "get", "가져오기", "get", "검색", "search", "찾기", "find",
			"저장", "save", "불러오기", "load", "로드", "load", "추가", "add", "제거", "remove", "확인", "check", "검사", "validate", "검증", "validate",
			"계산", "calculate", "변환", "convert", "정렬", "sort", "필터", "filter", "출력", "print", "입력", "input", "읽기", "read", "쓰기", "write",
			"열기", "open", "닫기", "close", "보내기", "send", "전송", "send", "받기", "receive", "수신", "receive", "로그인", "login", "로그아웃", "logout",
			"가입", "signup", "회원가입", "signup", "최근", "recent", "전체", "all", "모든", "all", "선택", "selected", "현재", "current", "다음", "next",
			"이전", "previous", "첫", "first", "첫번째", "first", "마지막", "last", "새", "new", "새로운", "new", "임시", "temp", "기본", "default",
			"총", "total", "금액", "amount", "수량", "quantity", "재고", "stock", "카테고리", "category", "분류", "category", "제목", "title", "내용", "content",
			"본문", "body", "작성자", "author", "이메일", "email", "메일", "mail", "이미지", "image", "사진", "photo", "링크", "link", "목표", "target",
			"횟수", "count", "배열", "array", "문자열", "string", "문자", "char", "숫자", "number", "함수", "function", "객체", "object", "서버", "server",
			"요청", "request", "응답", "response", "토큰", "token", "권한", "permission", "관리자", "admin", "그룹", "group", "팀", "team", "프로젝트", "project",
			"작업", "task", "할일", "todo", "일정", "schedule", "알림", "notification", "이벤트", "event", "로그", "log", "기록", "history", "버전", "version",
			"상세", "detail", "요약", "summary", "유효", "valid", "여부", "flag", "목록화", "listing", "인덱스", "index", "순서", "order", "방향", "direction",
			"속도", "speed", "거리", "distance", "무게", "weight", "온도", "temperature", "날씨", "weather", "도시", "city", "나라", "country", "국가", "country",
			"언어", "language", "단어", "word", "문장", "sentence", "질문", "question", "답", "answer", "정답", "answer", "문제", "problem", "레벨", "level",
			"게임", "game", "플레이어", "player", "적", "enemy", "체력", "health", "아이템", "item", "보상", "reward", "점", "point", "포인트", "point",
			"계정", "account", "프로필", "profile", "주문번호", "order id", "배송", "delivery", "상품명", "product name", "할인", "discount", "쿠폰", "coupon",
			"키", "key", "맵", "map", "노드", "node", "트리", "tree", "그래프", "graph", "큐", "queue", "스택", "stack", "부모", "parent", "자식", "child",
			"왼쪽", "left", "오른쪽", "right", "위", "top", "아래", "bottom", "행", "row", "열", "column", "칸", "cell", "표", "table", "줄", "line",
			"글자", "char", "텍스트", "text", "창", "window", "메뉴", "menu", "탭", "tab", "패널", "panel", "모달", "modal", "입력창", "input box",
			"초기화", "reset", "새로고침", "refresh", "연결", "connect", "해제", "disconnect", "다운로드", "download", "업로드", "upload", "복사", "copy",
			"붙여넣기", "paste", "실행", "run", "중지", "stop", "일시정지", "pause", "재생", "play", "다시", "re", "반복", "repeat", "처리", "handle",
			"관리", "manage", "표시", "show", "숨기기", "hide", "보이기", "show", "켜기", "enable", "끄기", "disable", "사용", "use", "있음", "exists",
		};
		for (size_t i = 0; i + 1 < sizeof(pairs) / sizeof(pairs[0]); i += 2) {
			d.insert(QString::fromUtf8(pairs[i]), QString::fromUtf8(pairs[i + 1]));
		}
		return d;
	}();
	static const int longest = [] {
		int n = 0;
		for (auto it = dictionary.constBegin(); it != dictionary.constEnd(); ++it) {
			n = qMax(n, int(it.key().size()));
		}
		return n;
	}();
	QStringList words;
	static const QRegularExpression separators(QStringLiteral("[\\s_\\-.,/]+"));
	for (QString part : korean.split(separators, Qt::SkipEmptyParts)) {
		part.chop(particleLength(part));
		qsizetype i = 0;
		QString unknown;
		const auto flushUnknown = [&] {
			if (!unknown.isEmpty()) {
				words << romanize(unknown);
				unknown.clear();
			}
		};
		while (i < part.size()) {
			if (!isSyllable(part[i])) {
				// Latin letters and digits stay as written.
				qsizetype j = i;
				while (j < part.size() && !isSyllable(part[j])) {
					++j;
				}
				flushUnknown();
				words << part.mid(i, j - i).toLower();
				i = j;
				continue;
			}
			int matched = 0;
			for (int len = int(qMin<qsizetype>(longest, part.size() - i)); len >= 1; --len) {
				const auto it = dictionary.constFind(part.mid(i, len));
				if (it != dictionary.constEnd()) {
					flushUnknown();
					words << it.value().split(QLatin1Char(' '));
					matched = len;
					break;
				}
			}
			if (matched) {
				i += matched;
			} else {
				unknown += part[i];
				++i;
			}
		}
		flushUnknown();
	}
	return words;
}

} // namespace Hangul
