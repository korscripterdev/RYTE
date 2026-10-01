// Builds RYTE-Setup.exe: the setup stub followed by the installer kit, the
// application and a trailer pointing at both.
//
//   ryte_pack --stub ryte_setup_stub.exe --kit <dir> --app <dir> --version 0.6.0 --out RYTE-Setup.exe

#include "../common/Pak.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>

namespace {

uint64_t fileSize(const std::wstring &path)
{
	WIN32_FILE_ATTRIBUTE_DATA data;
	if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
		return 0;
	}
	return (uint64_t(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
	std::wstring stub, kit, app, out, version;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::wstring key = argv[i];
		const std::wstring value = argv[i + 1];
		if (key == L"--stub") {
			stub = value;
		} else if (key == L"--kit") {
			kit = value;
		} else if (key == L"--app") {
			app = value;
		} else if (key == L"--out") {
			out = value;
		} else if (key == L"--version") {
			version = value;
		}
	}
	if (stub.empty() || kit.empty() || app.empty() || out.empty()) {
		std::fwprintf(stderr, L"usage: ryte_pack --stub <exe> --kit <dir> --app <dir> --version <v> --out <exe>\n");
		return 2;
	}
	if (!CopyFileW(stub.c_str(), out.c_str(), FALSE)) {
		std::fwprintf(stderr, L"cannot copy the stub to %ls\n", out.c_str());
		return 1;
	}
	const auto log = [](const std::string &path) { std::printf("  %s\n", path.c_str()); };

	pak::SetupTrailer trailer {};
	std::strncpy(trailer.magic, pak::kTrailerMagic, sizeof(trailer.magic) - 1);
	std::strncpy(trailer.version, pak::narrow(version).c_str(), sizeof(trailer.version) - 1);

	std::printf("Packing the installer kit...\n");
	trailer.kitOffset = fileSize(out);
	if (!pak::create(kit, out, true, log)) {
		std::fwprintf(stderr, L"packing %ls failed\n", kit.c_str());
		return 1;
	}
	trailer.kitSize = fileSize(out) - trailer.kitOffset;

	std::printf("Packing RYTE (LZMS, this takes a while)...\n");
	trailer.appOffset = fileSize(out);
	if (!pak::create(app, out, true, log)) {
		std::fwprintf(stderr, L"packing %ls failed\n", app.c_str());
		return 1;
	}
	trailer.appSize = fileSize(out) - trailer.appOffset;

	HANDLE f = CreateFileW(out.c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	DWORD written = 0;
	const bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, &trailer, sizeof(trailer), &written, nullptr) && written == sizeof(trailer);
	if (f != INVALID_HANDLE_VALUE) {
		CloseHandle(f);
	}
	if (!ok) {
		std::fwprintf(stderr, L"cannot finish %ls\n", out.c_str());
		return 1;
	}
	std::printf("Wrote %ls (%.1f MB)\n", out.c_str(), fileSize(out) / 1048576.0);
	return 0;
}
