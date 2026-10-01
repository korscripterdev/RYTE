#include "Pak.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <compressapi.h>

#include <algorithm>
#include <cstring>
#include <future>
#include <thread>

namespace pak {

namespace {

constexpr char kMagic[8] = { 'R', 'Y', 'T', 'E', 'P', 'A', 'K', '1' };
enum Method : uint8_t { Stored = 0, Lzms = 1 };

class File
{
public:
	File(const std::wstring &path, bool write, bool append = false)
	{
		m_handle = CreateFileW(path.c_str(), write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, nullptr,
			write ? (append ? OPEN_ALWAYS : CREATE_ALWAYS) : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (append && ok()) {
			LARGE_INTEGER zero {};
			SetFilePointerEx(m_handle, zero, nullptr, FILE_END);
		}
	}
	~File()
	{
		if (ok()) {
			CloseHandle(m_handle);
		}
	}
	bool ok() const { return m_handle != INVALID_HANDLE_VALUE; }
	bool seek(uint64_t pos)
	{
		LARGE_INTEGER p;
		p.QuadPart = LONGLONG(pos);
		return SetFilePointerEx(m_handle, p, nullptr, FILE_BEGIN) != 0;
	}
	uint64_t size() const
	{
		LARGE_INTEGER s {};
		GetFileSizeEx(m_handle, &s);
		return uint64_t(s.QuadPart);
	}
	bool read(void *data, uint64_t length)
	{
		auto *p = static_cast<char *>(data);
		while (length > 0) {
			DWORD chunk = DWORD(std::min<uint64_t>(length, 64u << 20));
			DWORD got = 0;
			if (!ReadFile(m_handle, p, chunk, &got, nullptr) || got != chunk) {
				return false;
			}
			p += got;
			length -= got;
		}
		return true;
	}
	bool write(const void *data, uint64_t length)
	{
		auto *p = static_cast<const char *>(data);
		while (length > 0) {
			DWORD chunk = DWORD(std::min<uint64_t>(length, 64u << 20));
			DWORD done = 0;
			if (!WriteFile(m_handle, p, chunk, &done, nullptr) || done != chunk) {
				return false;
			}
			p += done;
			length -= done;
		}
		return true;
	}
	template<typename T> bool get(T &value) { return read(&value, sizeof(T)); }
	template<typename T> bool put(const T &value) { return write(&value, sizeof(T)); }

private:
	HANDLE m_handle = INVALID_HANDLE_VALUE;
};

bool makeDirs(const std::wstring &dir)
{
	if (dir.empty() || GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) {
		return true;
	}
	const size_t slash = dir.find_last_of(L"\\/");
	if (slash != std::wstring::npos && slash > 2) {
		makeDirs(dir.substr(0, slash));
	}
	return CreateDirectoryW(dir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

std::wstring lastError(const std::wstring &what)
{
	wchar_t *message = nullptr;
	FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, GetLastError(), 0,
		reinterpret_cast<wchar_t *>(&message), 0, nullptr);
	std::wstring result = what + L": " + (message ? message : L"");
	LocalFree(message);
	return result;
}

void collect(const std::wstring &root, const std::wstring &relative, std::vector<std::wstring> &files)
{
	WIN32_FIND_DATAW data;
	const std::wstring dir = relative.empty() ? root : root + L"\\" + relative;
	HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &data);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		const std::wstring name = data.cFileName;
		if (name == L"." || name == L"..") {
			continue;
		}
		const std::wstring rel = relative.empty() ? name : relative + L"\\" + name;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			collect(root, rel, files);
		} else {
			files.push_back(rel);
		}
	} while (FindNextFileW(find, &data));
	FindClose(find);
}

} // namespace

std::wstring widen(const std::string &utf8)
{
	if (utf8.empty()) {
		return {};
	}
	const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
	std::wstring out(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), out.data(), n);
	return out;
}

std::string narrow(const std::wstring &wide)
{
	if (wide.empty()) {
		return {};
	}
	const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(wide.size()), nullptr, 0, nullptr, nullptr);
	std::string out(size_t(n), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(wide.size()), out.data(), n, nullptr, nullptr);
	return out;
}

bool readTrailer(const std::wstring &exePath, SetupTrailer &trailer)
{
	File f(exePath, false);
	if (!f.ok() || f.size() < sizeof(SetupTrailer)) {
		return false;
	}
	f.seek(f.size() - sizeof(SetupTrailer));
	return f.get(trailer) && std::strncmp(trailer.magic, kTrailerMagic, sizeof(kTrailerMagic)) == 0;
}

bool list(const std::wstring &file, uint64_t offset, uint64_t size, std::vector<Entry> &entries, uint64_t *totalSize)
{
	File f(file, false);
	if (!f.ok() || !f.seek(offset)) {
		return false;
	}
	char magic[8];
	uint32_t count = 0;
	uint64_t total = 0;
	if (!f.read(magic, 8) || std::memcmp(magic, kMagic, 8) != 0 || !f.get(count) || !f.get(total)) {
		return false;
	}
	if (totalSize) {
		*totalSize = total;
	}
	uint64_t pos = offset + 8 + 4 + 8;
	for (uint32_t i = 0; i < count; ++i) {
		uint16_t length = 0;
		Entry e;
		uint64_t stored = 0;
		uint8_t method = 0;
		if (!f.get(length)) {
			return false;
		}
		e.path.resize(length);
		if (!f.read(e.path.data(), length) || !f.get(e.size) || !f.get(stored) || !f.get(method)) {
			return false;
		}
		pos += 2 + length + 8 + 8 + 1 + stored;
		if (pos > offset + size || !f.seek(pos)) {
			return false;
		}
		entries.push_back(std::move(e));
	}
	return true;
}

bool extract(const std::wstring &file, uint64_t offset, uint64_t size, const std::wstring &targetDir, const Progress &progress,
	std::wstring *error, std::vector<std::string> *written)
{
	const auto fail = [error](const std::wstring &message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	File f(file, false);
	if (!f.ok() || !f.seek(offset)) {
		return fail(lastError(L"Cannot read the setup file"));
	}
	char magic[8];
	uint32_t count = 0;
	uint64_t total = 0;
	if (!f.read(magic, 8) || std::memcmp(magic, kMagic, 8) != 0 || !f.get(count) || !f.get(total)) {
		return fail(L"The setup file is damaged. Download it again.");
	}
	DECOMPRESSOR_HANDLE decompressor = nullptr;
	if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decompressor)) {
		return fail(lastError(L"Cannot start decompression"));
	}
	struct Closer
	{
		DECOMPRESSOR_HANDLE h;
		~Closer() { CloseDecompressor(h); }
	} closer { decompressor };

	uint64_t done = 0;
	uint64_t consumed = 8 + 4 + 8;
	std::vector<char> stored;
	std::vector<char> plain;
	for (uint32_t i = 0; i < count; ++i) {
		uint16_t length = 0;
		std::string path;
		uint64_t fileSize = 0;
		uint64_t storedSize = 0;
		uint8_t method = 0;
		if (!f.get(length)) {
			return fail(L"The setup file is damaged. Download it again.");
		}
		path.resize(length);
		if (!f.read(path.data(), length) || !f.get(fileSize) || !f.get(storedSize) || !f.get(method)) {
			return fail(L"The setup file is damaged. Download it again.");
		}
		consumed += 2 + length + 17 + storedSize;
		if (consumed > size || path.find("..") != std::string::npos) {
			return fail(L"The setup file is damaged. Download it again.");
		}
		if (progress && !progress(done, total, path)) {
			return fail(L"Cancelled");
		}
		stored.resize(size_t(storedSize));
		if (!f.read(stored.data(), storedSize)) {
			return fail(L"The setup file is damaged. Download it again.");
		}
		const char *data = stored.data();
		if (method == Lzms) {
			plain.resize(size_t(fileSize));
			SIZE_T got = 0;
			if (!Decompress(decompressor, stored.data(), SIZE_T(storedSize), plain.data(), SIZE_T(fileSize), &got) || got != fileSize) {
				return fail(L"The setup file is damaged. Download it again.");
			}
			data = plain.data();
		}
		std::wstring target = targetDir + L"\\" + widen(path);
		std::replace(target.begin(), target.end(), L'/', L'\\');
		makeDirs(target.substr(0, target.find_last_of(L'\\')));
		File out(target, true);
		if (!out.ok()) {
			return fail(lastError(L"Cannot write " + target));
		}
		if (!out.write(data, fileSize)) {
			return fail(lastError(L"Cannot write " + target));
		}
		if (written) {
			written->push_back(path);
		}
		done += fileSize;
	}
	if (progress) {
		progress(total, total, std::string());
	}
	return true;
}

bool create(const std::wstring &sourceDir, const std::wstring &out, bool append, const std::function<void(const std::string &)> &log)
{
	std::vector<std::wstring> files;
	collect(sourceDir, std::wstring(), files);
	std::sort(files.begin(), files.end());

	struct Packed
	{
		std::string path;
		std::vector<char> data;
		uint64_t size = 0;
		uint8_t method = Stored;
		bool ok = false;
	};
	// Compress files in parallel; LZMS is slow but compresses well.
	const auto pack = [&sourceDir](const std::wstring &rel) {
		Packed p;
		std::string path = narrow(rel);
		std::replace(path.begin(), path.end(), '\\', '/');
		p.path = path;
		File in(sourceDir + L"\\" + rel, false);
		if (!in.ok()) {
			return p;
		}
		std::vector<char> raw(size_t(in.size()));
		if (!in.read(raw.data(), raw.size())) {
			return p;
		}
		p.size = raw.size();
		COMPRESSOR_HANDLE compressor = nullptr;
		if (raw.size() >= 1024 && CreateCompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &compressor)) {
			SIZE_T needed = 0;
			Compress(compressor, raw.data(), raw.size(), nullptr, 0, &needed);
			std::vector<char> packed(needed);
			SIZE_T got = 0;
			if (needed > 0 && Compress(compressor, raw.data(), raw.size(), packed.data(), packed.size(), &got) && got < raw.size()) {
				packed.resize(got);
				p.data = std::move(packed);
				p.method = Lzms;
			}
			CloseCompressor(compressor);
		}
		if (p.method == Stored) {
			p.data = std::move(raw);
		}
		p.ok = true;
		return p;
	};

	uint64_t total = 0;
	std::vector<Packed> packed(files.size());
	const size_t workers = std::max<size_t>(1, std::thread::hardware_concurrency());
	for (size_t start = 0; start < files.size(); start += workers) {
		std::vector<std::future<Packed>> batch;
		for (size_t i = start; i < std::min(files.size(), start + workers); ++i) {
			batch.push_back(std::async(std::launch::async, pack, files[i]));
		}
		for (size_t i = 0; i < batch.size(); ++i) {
			packed[start + i] = batch[i].get();
			if (!packed[start + i].ok) {
				log("cannot read " + packed[start + i].path);
				return false;
			}
			total += packed[start + i].size;
			if (log) {
				log(packed[start + i].path);
			}
		}
	}

	File f(out, true, append);
	if (!f.ok()) {
		return false;
	}
	f.write(kMagic, 8);
	f.put(uint32_t(packed.size()));
	f.put(total);
	for (const Packed &p : packed) {
		f.put(uint16_t(p.path.size()));
		f.write(p.path.data(), p.path.size());
		f.put(p.size);
		f.put(uint64_t(p.data.size()));
		f.put(p.method);
		if (!f.write(p.data.data(), p.data.size())) {
			return false;
		}
	}
	return true;
}

} // namespace pak
