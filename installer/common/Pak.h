#pragma once

// RYTE's installer archive (.ryp): files compressed one by one with LZMS from
// the Windows Compression API (cabinet.dll), so the setup stub, the installer
// and the packer need no extra libraries. Plain C++ and Win32, no Qt.
//
//   "RYTEPAK1"  u32 count  u64 totalSize
//   count × { u16 pathLength, path (UTF-8, '/'), u64 size, u64 storedSize, u8 method, data }
//
// A finished setup is: stub.exe | kit.ryp | app.ryp | SetupTrailer.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pak {

#pragma pack(push, 1)
struct SetupTrailer
{
	char magic[16];       // "RYTE-SETUP-v1"
	uint64_t kitOffset;   // installer UI and its Qt runtime
	uint64_t kitSize;
	uint64_t appOffset;   // RYTE itself
	uint64_t appSize;
	char version[32];
};
#pragma pack(pop)

constexpr char kTrailerMagic[] = "RYTE-SETUP-v1";

// Reads the trailer at the end of a setup executable.
bool readTrailer(const std::wstring &exePath, SetupTrailer &trailer);

struct Entry
{
	std::string path; // relative, '/' separated
	uint64_t size = 0;
};

// Lists the files of the archive stored at [offset, offset + size) in file.
bool list(const std::wstring &file, uint64_t offset, uint64_t size, std::vector<Entry> &entries, uint64_t *totalSize = nullptr);

// Extracts the archive into targetDir. progress(doneBytes, totalBytes, path)
// returns false to cancel. Returns false and fills error on failure.
using Progress = std::function<bool(uint64_t done, uint64_t total, const std::string &path)>;
bool extract(const std::wstring &file, uint64_t offset, uint64_t size, const std::wstring &targetDir, const Progress &progress,
	std::wstring *error = nullptr, std::vector<std::string> *written = nullptr);

// Packs every file under sourceDir into an archive appended to out (packer only).
bool create(const std::wstring &sourceDir, const std::wstring &out, bool append, const std::function<void(const std::string &)> &log);

std::wstring widen(const std::string &utf8);
std::string narrow(const std::wstring &wide);

} // namespace pak
