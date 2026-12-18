cmake_minimum_required(VERSION 3.21)

project(RYTE
	VERSION 0.29.0
	DESCRIPTION "RYTE - a fast, native code editor"
	LANGUAGES C CXX)

if(APPLE)
	enable_language(OBJCXX) # WKWebView backend of the web browser
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(RYTE_WOFF2 "Fetch brotli + woff2 to support .woff2 fonts in the font viewer" ON)
option(RYTE_TESTS "Build the unit tests (ctest)" ON)
set(RYTE_UPDATE_REPO "korscripterdev/RYTE" CACHE STRING "GitHub repository (owner/name) whose releases Help > Check for Updates reads")
option(RYTE_DISASM "Fetch Capstone (BSD) for the reversing workspace's disassembler" ON)
option(RYTE_JAVA_DECOMPILERS "Download CFR (MIT) and Vineflower (Apache 2.0) for decompiling .jar and .class files" ON)
option(RYTE_DECOMPILER "Fetch Ghidra's decompiler (Apache 2.0, via ghidra-native) and build ryte-decompile for F5" ON)
option(RYTE_EXTENSION_HOST "Fetch QuickJS and build ryte-exthost, which runs JavaScript extensions" ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Widgets Network Svg Concurrent Xml OpenGLWidgets LinguistTools)

# Homebrew Qt normally contains only the host architecture. Diagnose an
# incompatible universal build before downloading dependencies or compiling.
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
	get_target_property(RYTE_QT_CORE_BINARY Qt6::Core IMPORTED_LOCATION_RELEASE)
	if(NOT RYTE_QT_CORE_BINARY)
		get_target_property(RYTE_QT_CORE_BINARY Qt6::Core IMPORTED_LOCATION)
	endif()
	if(EXISTS "${RYTE_QT_CORE_BINARY}")
		execute_process(COMMAND /usr/bin/lipo -archs "${RYTE_QT_CORE_BINARY}"
			OUTPUT_VARIABLE RYTE_QT_ARCHS OUTPUT_STRIP_TRAILING_WHITESPACE
			RESULT_VARIABLE RYTE_QT_ARCHS_RESULT ERROR_QUIET)
		if(RYTE_QT_ARCHS_RESULT EQUAL 0)
			string(REPLACE " " ";" RYTE_QT_ARCHS "${RYTE_QT_ARCHS}")
			foreach(arch IN LISTS CMAKE_OSX_ARCHITECTURES)
				if(NOT arch IN_LIST RYTE_QT_ARCHS)
					message(FATAL_ERROR
						"Requested macOS architecture ${arch}, but Qt at ${RYTE_QT_CORE_BINARY} "
						"contains only: ${RYTE_QT_ARCHS}. "
						"For this Mac use: ./scripts/build.sh release. "
						"For macos-universal install a Qt SDK containing arm64 and x86_64.")
				endif()
			endforeach()
		endif()
	endif()
endif()
# JavaScript for Dev Studio games and apps (QJSEngine). Part of every Qt install with Qt Quick.
find_package(Qt6 6.7 QUIET COMPONENTS Qml)
# Audio/video editors use Qt Multimedia. Deploy Qt's FFmpeg plugin when available;
# SDKs with only a native backend use the installed FFmpeg CLI for custom-frame export.
find_package(Qt6 6.7 REQUIRED COMPONENTS Multimedia MultimediaWidgets)
# HTML preview and the built-in web browser (Chromium). Optional as well.
find_package(Qt6 6.7 QUIET COMPONENTS WebEngineWidgets)
# PDF viewer (PDFium). Optional too.
find_package(Qt6 6.7 QUIET COMPONENTS PdfWidgets)
# File › Print… (part of every Qt desktop install, but still optional).
find_package(Qt6 6.7 QUIET COMPONENTS PrintSupport)
# SQLite browser for .db / .sqlite files (Qt SQL with its SQLite driver). Optional.
find_package(Qt6 6.7 QUIET COMPONENTS Sql)
# WebSocket client in the API workbench. Optional.
find_package(Qt6 6.7 QUIET COMPONENTS WebSockets)
# Unit tests (tests/). Optional.
find_package(Qt6 6.7 QUIET COMPONENTS Test)

# Xcode 26's macOS SDK no longer has the AGL framework, which Qt before 6.9 still links for
# OpenGL. RYTE never uses AGL, so leave it out (no effect on SDKs that still have it).
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
	get_target_property(RYTE_GL_LIBS WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
	if(RYTE_GL_LIBS)
		list(FILTER RYTE_GL_LIBS EXCLUDE REGEX "AGL")
		set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${RYTE_GL_LIBS}")
	endif()
endif()

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# Optional WOFF2 support (Google woff2 decoder + brotli)
# ---------------------------------------------------------------------------
if(RYTE_WOFF2)
	include(FetchContent)
	set(BROTLI_DISABLE_TESTS ON CACHE BOOL "" FORCE)
	set(BROTLI_BUNDLED_MODE ON CACHE BOOL "" FORCE)
	set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(brotli
		GIT_REPOSITORY https://github.com/google/brotli.git
		GIT_TAG v1.1.0
		GIT_SHALLOW TRUE)
	# woff2's own CMake project relies on pkg-config, so only download it and
	# compile the decoder sources ourselves.
	FetchContent_Declare(woff2
		GIT_REPOSITORY https://github.com/google/woff2.git
		GIT_TAG v1.0.2
		GIT_SHALLOW TRUE
		SOURCE_SUBDIR _ryte_do_not_add)
	FetchContent_MakeAvailable(brotli woff2)

	add_library(ryte_woff2 STATIC
		${woff2_SOURCE_DIR}/src/woff2_dec.cc
		${woff2_SOURCE_DIR}/src/woff2_common.cc
		${woff2_SOURCE_DIR}/src/woff2_out.cc
		${woff2_SOURCE_DIR}/src/table_tags.cc
		${woff2_SOURCE_DIR}/src/variable_length.cc)
	target_include_directories(ryte_woff2
		PUBLIC ${woff2_SOURCE_DIR}/include
		PRIVATE ${woff2_SOURCE_DIR}/src ${brotli_SOURCE_DIR}/c/include)
	target_link_libraries(ryte_woff2 PRIVATE brotlidec)
	if(MSVC)
		target_compile_options(ryte_woff2 PRIVATE /w)
	else()
		target_compile_options(ryte_woff2 PRIVATE -w)
	endif()
endif()

# ---------------------------------------------------------------------------
# Disassembler for the reversing workspace: Capstone (BSD), x86, ARM, ARM64, MIPS, RISC-V, PowerPC
# ---------------------------------------------------------------------------
if(RYTE_DISASM)
	include(FetchContent)
	set(CAPSTONE_ARCHITECTURE_DEFAULT OFF CACHE BOOL "" FORCE)
	foreach(arch X86 ARM ARM64 MIPS RISCV PPC)
		set(CAPSTONE_${arch}_SUPPORT ON CACHE BOOL "" FORCE)
	endforeach()
	set(CAPSTONE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(CAPSTONE_BUILD_CSTOOL OFF CACHE BOOL "" FORCE)
	set(CAPSTONE_INSTALL OFF CACHE BOOL "" FORCE)
	set(CAPSTONE_BUILD_MACOS_THIN ON CACHE BOOL "" FORCE)
	FetchContent_Declare(capstone
		GIT_REPOSITORY https://github.com/capstone-engine/capstone.git
		GIT_TAG 5.0.3
		GIT_SHALLOW TRUE)
	FetchContent_MakeAvailable(capstone)
	set_target_properties(capstone PROPERTIES AUTOMOC OFF)
endif()

# ---------------------------------------------------------------------------
# KSyntaxHighlighting (vendored, MIT) — 370+ language definitions
# ---------------------------------------------------------------------------
set(KSH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ksyntaxhighlighting)
file(GLOB KSH_SOURCES CONFIGURE_DEPENDS ${KSH_DIR}/src/*.cpp ${KSH_DIR}/src/*.h ${KSH_DIR}/src/*.hpp)
add_library(ryte_ksyntaxhighlighting STATIC ${KSH_SOURCES} ${KSH_DIR}/generated/ksyntaxhighlighting_logging.cpp)
set_target_properties(ryte_ksyntaxhighlighting PROPERTIES AUTOMOC ON)
target_include_directories(ryte_ksyntaxhighlighting
	PUBLIC ${KSH_DIR}/src ${KSH_DIR}/generated)
# Only load definitions bundled with RYTE, never ones installed on the system.
target_compile_definitions(ryte_ksyntaxhighlighting PRIVATE NO_STANDARD_PATHS QT_USE_QSTRINGBUILDER)
target_link_libraries(ryte_ksyntaxhighlighting PUBLIC Qt6::Core Qt6::Gui)
# The library always initializes a "theme_data" resource; ship its fallback themes.
qt_add_resources(ryte_ksyntaxhighlighting "theme_data"
	PREFIX "/org.kde.syntax-highlighting/themes"
	BASE ${KSH_DIR}/themes
	FILES ${KSH_DIR}/themes/breeze-dark.theme ${KSH_DIR}/themes/breeze-light.theme)
if(MSVC)
	target_compile_options(ryte_ksyntaxhighlighting PRIVATE /W0 /utf-8 /permissive-)
else()
	target_compile_options(ryte_ksyntaxhighlighting PRIVATE -w)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
file(GLOB_RECURSE RYTE_SOURCES CONFIGURE_DEPENDS
	${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)
if(APPLE)
	file(GLOB_RECURSE RYTE_OBJC_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.mm)
	list(APPEND RYTE_SOURCES ${RYTE_OBJC_SOURCES})
endif()
list(FILTER RYTE_SOURCES EXCLUDE REGEX "/src/exthost/")
list(FILTER RYTE_SOURCES EXCLUDE REGEX "/src/(player|mcp)/") # separate programs, below
list(FILTER RYTE_SOURCES EXCLUDE REGEX "/src/completion/")
if(NOT TARGET Qt6::WebEngineWidgets)
	list(FILTER RYTE_SOURCES EXCLUDE REGEX "/src/web/")
	message(STATUS "Qt WebEngine not found: HTML preview and web browser disabled")
endif()
if(NOT TARGET Qt6::PdfWidgets)
	list(FILTER RYTE_SOURCES EXCLUDE REGEX "/src/pdf/")
	message(STATUS "Qt PDF not found: PDF viewer disabled")
endif()
if(NOT TARGET Qt6::Sql)
	list(FILTER RYTE_SOURCES EXCLUDE REGEX "/src/sql/")
	message(STATUS "Qt SQL not found: SQLite browser disabled")
endif()

# The offline completion engine: Qt Core only, so the unit tests and other front ends (the
# terminal IDE through ryte_completion_c.h) can use it without the GUI.
file(GLOB_RECURSE RYTE_COMPLETION_SOURCES CONFIGURE_DEPENDS
	${CMAKE_CURRENT_SOURCE_DIR}/src/completion/*.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/completion/*.h)
add_library(ryte_completion STATIC ${RYTE_COMPLETION_SOURCES})
target_include_directories(ryte_completion PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ryte_completion PUBLIC Qt6::Core Qt6::Concurrent)
set_target_properties(ryte_completion PROPERTIES AUTOMOC ON)
if(MSVC)
	target_compile_options(ryte_completion PRIVATE /W3 /utf-8 /permissive- /FS)
else()
	target_compile_options(ryte_completion PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

set(RYTE_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources/ryte.qrc)

if(WIN32)
	set(RYTE_PLATFORM_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources/app/ryte.rc ${CMAKE_CURRENT_SOURCE_DIR}/resources/app/ryte.manifest)
elseif(APPLE)
	set(RYTE_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/resources/app/ryte.icns)
	set_source_files_properties(${RYTE_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
	set(RYTE_PLATFORM_RESOURCES ${RYTE_ICNS})
endif()

qt_add_executable(ryte WIN32 MACOSX_BUNDLE
	${RYTE_SOURCES}
	${RYTE_RESOURCES}
	${RYTE_PLATFORM_RESOURCES})

target_include_directories(ryte PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(ryte PRIVATE
	RYTE_VERSION="${PROJECT_VERSION}"
	RYTE_UPDATE_REPO="${RYTE_UPDATE_REPO}"
	RYTE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} RYTE_VERSION_MINOR=${PROJECT_VERSION_MINOR} RYTE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
	QT_NO_KEYWORDS_DEPRECATED)

target_link_libraries(ryte PRIVATE
	Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Svg Qt6::Concurrent Qt6::Xml Qt6::OpenGLWidgets
	ryte_ksyntaxhighlighting ryte_completion)
if(TARGET Qt6::Qml)
	target_link_libraries(ryte PRIVATE Qt6::Qml)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_QML=1)
endif()

# Syntax definitions are compiled in as resources and loaded by KSyntaxHighlighting.
file(GLOB KSH_SYNTAX_FILES CONFIGURE_DEPENDS ${KSH_DIR}/syntax/*.xml)
file(GLOB RYTE_SYNTAX_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/syntax/*.xml)
qt_add_resources(ryte "ksh_syntax"
	PREFIX "/org.kde.syntax-highlighting/syntax-addons"
	BASE ${KSH_DIR}/syntax
	FILES ${KSH_SYNTAX_FILES})
qt_add_resources(ryte "ryte_syntax"
	PREFIX "/org.kde.syntax-highlighting/syntax-addons"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/syntax
	FILES ${RYTE_SYNTAX_FILES})
file(GLOB RYTE_LANGUAGE_DATA CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/languages/*.json)
qt_add_resources(ryte "ryte_languages"
	PREFIX "/languages"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/languages
	FILES ${RYTE_LANGUAGE_DATA})
qt_add_resources(ryte "ryte_settings"
	PREFIX "/settings"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/settings
	FILES ${CMAKE_CURRENT_SOURCE_DIR}/resources/settings/schema.json)
file(GLOB RYTE_SNIPPETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/snippets/*.json)
qt_add_resources(ryte "ryte_snippets"
	PREFIX "/snippets"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/snippets
	FILES ${RYTE_SNIPPETS})

# Bundled fonts (SIL Open Font License): SUITE for the interface, D2Coding for Hangul in code.
file(GLOB RYTE_FONTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/*.ttf)
set(RYTE_SUITE_LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/SUITE-OFL.txt)
qt_add_resources(ryte "ryte_fonts" BIG_RESOURCES
	PREFIX "/fonts"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts
	FILES ${RYTE_FONTS} ${RYTE_SUITE_LICENSE})
if(APPLE)
	set_source_files_properties(${RYTE_SUITE_LICENSE} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/licenses")
	target_sources(ryte PRIVATE ${RYTE_SUITE_LICENSE})
else()
	add_custom_command(TARGET ryte POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ryte>/licenses"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RYTE_SUITE_LICENSE} "$<TARGET_FILE_DIR:ryte>/licenses/SUITE-OFL.txt"
		VERBATIM)
endif()

file(GLOB RYTE_HELP CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/help/*.md)
qt_add_resources(ryte "ryte_help"
	PREFIX "/help"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/help
	FILES ${RYTE_HELP})

# RYTE's own translations as tables, for editing the language pack (Theme Studio › Language pack).
file(GLOB RYTE_STRING_TABLES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/translations/strings/*.json)
qt_add_resources(ryte "ryte_string_tables" BIG_RESOURCES
	PREFIX "/i18n-strings"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/translations/strings
	FILES ${RYTE_STRING_TABLES})

# Dev Studio's game engine runtime (JavaScript): run in RYTE and in exported HTML5 games.
file(GLOB RYTE_ENGINE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/engine/*)
qt_add_resources(ryte "ryte_engine"
	PREFIX "/engine"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/engine
	FILES ${RYTE_ENGINE_FILES})

# Extension templates for Extensions › New Extension (copied, with names filled in).
file(GLOB_RECURSE RYTE_EXTENSION_TEMPLATES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/extension-templates/*)
qt_add_resources(ryte "ryte_extension_templates"
	PREFIX "/extension-templates"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/extension-templates
	FILES ${RYTE_EXTENSION_TEMPLATES})

if(TARGET Qt6::WebEngineWidgets)
	target_link_libraries(ryte PRIVATE Qt6::WebEngineWidgets)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_WEBENGINE=1)
	if(WIN32)
		# The browser tab uses Microsoft Edge WebView2 (a current Chromium; Google
		# blocks Qt WebEngine's older one). Only headers and the static loader are
		# needed from the SDK, so nothing extra ships next to RYTE.exe.
		include(FetchContent)
		FetchContent_Declare(webview2
			URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.4258.31/microsoft.web.webview2.1.0.4258.31.nupkg
			URL_HASH SHA256=56F7F4B8BF9AEE4B8EFEFBBDD4F67D5F74EBD1B100ED0806DA71BF76AF481AA9
			DOWNLOAD_NAME webview2.zip
			DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
		FetchContent_MakeAvailable(webview2)
		if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "ARM64")
			set(RYTE_WEBVIEW2_ARCH arm64)
		elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
			set(RYTE_WEBVIEW2_ARCH x64)
		else()
			set(RYTE_WEBVIEW2_ARCH x86)
		endif()
		target_include_directories(ryte PRIVATE ${webview2_SOURCE_DIR}/build/native/include)
		target_link_libraries(ryte PRIVATE ${webview2_SOURCE_DIR}/build/native/${RYTE_WEBVIEW2_ARCH}/WebView2LoaderStatic.lib shlwapi version)
		target_compile_definitions(ryte PRIVATE RYTE_HAS_WEBVIEW2=1)
	elseif(APPLE)
		target_link_libraries(ryte PRIVATE "-framework WebKit" "-framework AppKit")
	endif()
endif()
if(APPLE)
	# AgentDisplay: programs the AI plays run on an invisible screen; RYTE captures and drives their window
	target_link_libraries(ryte PRIVATE "-framework AppKit" "-framework ScreenCaptureKit" "-framework ApplicationServices")
	set_source_files_properties(src/agent/AgentDisplay.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()

if(TARGET Qt6::PdfWidgets)
	target_link_libraries(ryte PRIVATE Qt6::Pdf Qt6::PdfWidgets)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_PDF=1)
endif()

target_link_libraries(ryte PRIVATE Qt6::Multimedia Qt6::MultimediaWidgets)
target_compile_definitions(ryte PRIVATE RYTE_HAS_MULTIMEDIA=1)

if(TARGET Qt6::WebSockets)
	target_link_libraries(ryte PRIVATE Qt6::WebSockets)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_WEBSOCKETS=1)
endif()
if(TARGET Qt6::Sql)
	target_link_libraries(ryte PRIVATE Qt6::Sql)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_SQL=1)
endif()

if(TARGET Qt6::PrintSupport)
	target_link_libraries(ryte PRIVATE Qt6::PrintSupport)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_PRINT=1)
endif()

if(RYTE_WOFF2)
	target_link_libraries(ryte PRIVATE ryte_woff2 brotlidec)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_WOFF2=1)
endif()

if(RYTE_DISASM)
	target_link_libraries(ryte PRIVATE capstone::capstone)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_DISASM=1)
endif()

if(WIN32)
	target_link_libraries(ryte PRIVATE dwmapi shell32 imm32 advapi32 dbghelp psapi user32 gdi32) # user32, gdi32: AgentDisplay captures and drives the AI program window # imm32: English input switching (InputSource); advapi32: Credential Manager (Secrets); dbghelp, psapi: stack traces and memory in logs and crash reports
elseif(APPLE)
	target_link_libraries(ryte PRIVATE iconv "-framework Carbon") # legacy text encodings (TextCodec), input sources (InputSource)
endif()

if(MSVC)
	target_compile_options(ryte PRIVATE /W3 /utf-8 /permissive- /FS)
else()
	target_compile_options(ryte PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

set_target_properties(ryte PROPERTIES
	OUTPUT_NAME "RYTE"
	MACOSX_BUNDLE_BUNDLE_NAME "RYTE"
	MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.korscripterdev.ryte"
	MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
	MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
	MACOSX_BUNDLE_ICON_FILE "ryte.icns"
	MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/resources/app/Info.plist.in)

# ---------------------------------------------------------------------------
# Extension host: a separate process so a broken extension can't take RYTE down.
# It sits next to RYTE.exe (Windows) or in RYTE.app/Contents/MacOS (macOS).
# ---------------------------------------------------------------------------
if(RYTE_EXTENSION_HOST)
	include(FetchContent)
	# QuickJS (MIT): a small engine with modern JavaScript (async/await, classes,
	# spread, modules). Only its sources are used; its own CMake project is skipped.
	FetchContent_Declare(quickjs
		GIT_REPOSITORY https://github.com/quickjs-ng/quickjs.git
		GIT_TAG v0.17.0
		GIT_SHALLOW TRUE
		SOURCE_SUBDIR _ryte_do_not_add)
	FetchContent_MakeAvailable(quickjs)
	add_library(ryte_quickjs STATIC
		${quickjs_SOURCE_DIR}/dtoa.c
		${quickjs_SOURCE_DIR}/libregexp.c
		${quickjs_SOURCE_DIR}/libunicode.c
		${quickjs_SOURCE_DIR}/quickjs.c)
	target_include_directories(ryte_quickjs PUBLIC ${quickjs_SOURCE_DIR})
	set_target_properties(ryte_quickjs PROPERTIES C_STANDARD 11 C_EXTENSIONS ON AUTOMOC OFF)
	target_compile_definitions(ryte_quickjs PRIVATE _GNU_SOURCE)
	if(WIN32)
		target_compile_definitions(ryte_quickjs PRIVATE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
	else()
		target_link_libraries(ryte_quickjs PUBLIC m ${CMAKE_DL_LIBS})
	endif()
	if(MSVC)
		target_compile_options(ryte_quickjs PRIVATE /experimental:c11atomics /w)
	else()
		target_compile_options(ryte_quickjs PRIVATE -w)
	endif()

	qt_add_executable(ryte-exthost src/exthost/main.cpp)
	qt_add_resources(ryte-exthost "exthost_prelude"
		PREFIX "/exthost"
		BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/exthost"
		FILES src/exthost/prelude.js)
	target_link_libraries(ryte-exthost PRIVATE Qt6::Core ryte_quickjs)
	set_target_properties(ryte-exthost PROPERTIES WIN32_EXECUTABLE OFF MACOSX_BUNDLE OFF)
	if(MSVC)
		target_compile_options(ryte-exthost PRIVATE /W3 /utf-8 /permissive-)
		target_link_options(ryte-exthost PRIVATE /STACK:8388608) # QuickJS uses up to 4 MB of stack
	endif()
	add_dependencies(ryte ryte-exthost)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_EXTHOST)
	if(APPLE)
		add_custom_command(TARGET ryte POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ryte-exthost> $<TARGET_FILE_DIR:ryte>/
			VERBATIM)
	else()
		install(TARGETS ryte-exthost RUNTIME DESTINATION bin)
	endif()
endif()

# ryte-player: the desktop game player that Dev Studio's game export copies next to a game.
if(TARGET Qt6::Qml)
	qt_add_executable(ryte-player src/player/main.cpp src/studio/game/GameRuntime.cpp)
	qt_add_resources(ryte-player "player_engine" PREFIX "/engine" BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/engine FILES resources/engine/ryte-engine.js)
	target_include_directories(ryte-player PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	target_link_libraries(ryte-player PRIVATE Qt6::Gui Qt6::Qml Qt6::Multimedia)
	target_compile_definitions(ryte-player PRIVATE RYTE_HAS_QML=1 RYTE_HAS_MULTIMEDIA=1)
	set_target_properties(ryte-player PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE OFF)
	add_dependencies(ryte ryte-player)
	if(APPLE)
		add_custom_command(TARGET ryte POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ryte-player> $<TARGET_FILE_DIR:ryte>/
			VERBATIM)
	else()
		install(TARGETS ryte-player RUNTIME DESTINATION bin)
	endif()
endif()

# ryte-mcp: RYTE's window-free AI tools as an MCP server for command-line agents.
qt_add_executable(ryte-mcp src/mcp/main.cpp src/ai/AiRyteTools.cpp src/editor/TextTools.cpp src/editor/ListNumbering.cpp
	src/core/Settings.cpp src/core/Workspace.cpp src/reverse/BinaryFile.cpp src/reverse/Disassembler.cpp src/agent/AgentScreen.cpp
	)
target_include_directories(ryte-mcp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ryte-mcp PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
target_compile_definitions(ryte-mcp PRIVATE RYTE_VERSION="${PROJECT_VERSION}")
set_target_properties(ryte-mcp PROPERTIES WIN32_EXECUTABLE OFF MACOSX_BUNDLE OFF)
if(RYTE_DISASM)
	target_link_libraries(ryte-mcp PRIVATE capstone::capstone)
	target_compile_definitions(ryte-mcp PRIVATE RYTE_HAS_DISASM=1)
endif()
add_dependencies(ryte ryte-mcp)
if(APPLE)
	add_custom_command(TARGET ryte POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ryte-mcp> $<TARGET_FILE_DIR:ryte>/
		VERBATIM)
else()
	install(TARGETS ryte-mcp RUNTIME DESTINATION bin)
endif()

# ---------------------------------------------------------------------------
# F5 in the reversing workspace: Ghidra's decompiler (Apache 2.0) from ghidra-native, built as
# ryte-decompile (Ghidra's own console front end) plus a host sleighc that compiles the CPU
# specs at build time. RYTE runs it as a separate process, so a decompiler crash can't take the
# IDE down. Specs land in <build>/decompiler/<Processor> (RYTE.app/Contents/Resources/decompiler).
# ---------------------------------------------------------------------------
if(RYTE_DECOMPILER)
	include(FetchContent)
	find_package(Python3 COMPONENTS Interpreter)
	if(NOT Python3_FOUND)
		message(FATAL_ERROR "RYTE_DECOMPILER needs Python 3 to apply ghidra-native's patches (or configure with -DRYTE_DECOMPILER=OFF)")
	endif()
	FetchContent_Declare(ghidra_native
		GIT_REPOSITORY https://github.com/radareorg/ghidra-native.git
		GIT_TAG 0.7.4
		GIT_SHALLOW TRUE
		PATCH_COMMAND ${Python3_EXECUTABLE} scripts/apply_patches.py)
	FetchContent_MakeAvailable(ghidra_native) # no CMakeLists in it: this only downloads and patches

	find_package(ZLIB QUIET)
	# The library alone: ZLIB::ZLIB would add the SDK's usr/include as -isystem ahead of libc++'s headers.
	set(RYTE_ZLIB ${ZLIB_LIBRARIES})
	if(NOT ZLIB_FOUND)
		set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
		FetchContent_Declare(zlib
			GIT_REPOSITORY https://github.com/madler/zlib.git
			GIT_TAG v1.3.1
			GIT_SHALLOW TRUE)
		FetchContent_MakeAvailable(zlib)
		set_target_properties(zlibstatic PROPERTIES AUTOMOC OFF)
		target_include_directories(zlibstatic INTERFACE ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
		set(RYTE_ZLIB zlibstatic)
	endif()

	set(GHIDRA_DIR ${ghidra_native_SOURCE_DIR}/src/decompiler)
	set(GHIDRA_BASE marshal space float address pcoderaw translate opcodes metatype globalcontext xml)
	set(GHIDRA_DECOMP capability architecture options graph cover block cast typeop database cpool comment
		stringmanage modelrules fspec action loadimage varnode op type variable varmap jumptable emulate
		emulateutil flow userop expression multiprecision funcdata funcdata_block funcdata_varnode
		unionresolve funcdata_op pcodeinject heritage prefersplit rangeutil ruleaction subflow transform
		blockaction merge double coreaction condexe override dynamic crc32 prettyprint printlanguage printc
		printjava memstate opbehavior paramid signature constseq bitfield)
	set(GHIDRA_SLEIGH sleigh_arch inject_sleigh pcodeparse)
	set(GHIDRA_SLEIGH_CORE sleigh sleighbase slghsymbol slghpatexpress slghpattern semantics context
		slaformat compression filemanage pcodecompile grammar)
	set(GHIDRA_CONSOLE callgraph interface ifaceterm ifacedecomp testfunction libdecomp raw_arch xml_arch
		loadimage_xml consolemain)
	set(GHIDRA_SLEIGHC slgh_compile slghparse slghscan)
	foreach(set_name BASE DECOMP SLEIGH SLEIGH_CORE CONSOLE SLEIGHC)
		list(TRANSFORM GHIDRA_${set_name} PREPEND ${GHIDRA_DIR}/)
		list(TRANSFORM GHIDRA_${set_name} APPEND .cc)
	endforeach()

	add_library(ryte_ghidra_core STATIC ${GHIDRA_BASE} ${GHIDRA_SLEIGH_CORE})
	add_executable(ryte-decompile ${GHIDRA_DECOMP} ${GHIDRA_SLEIGH} ${GHIDRA_CONSOLE})
	add_executable(ryte-sleighc ${GHIDRA_SLEIGHC})
	foreach(t ryte_ghidra_core ryte-decompile ryte-sleighc)
		set_target_properties(${t} PROPERTIES CXX_STANDARD 14 AUTOMOC OFF AUTOUIC OFF AUTORCC OFF MACOSX_BUNDLE OFF)
		target_include_directories(${t} PRIVATE ${GHIDRA_DIR})
		if(MSVC)
			target_compile_definitions(${t} PRIVATE _WINDOWS _WIN32 _CRT_SECURE_NO_WARNINGS)
			target_compile_options(${t} PRIVATE /w /bigobj /EHsc)
		else()
			target_compile_options(${t} PRIVATE -w)
		endif()
	endforeach()
	target_link_libraries(ryte_ghidra_core PUBLIC ${RYTE_ZLIB})
	target_link_libraries(ryte-decompile PRIVATE ryte_ghidra_core)
	target_link_libraries(ryte-sleighc PRIVATE ryte_ghidra_core)

	# CPUs offered by the workspace's architecture picker; other Ghidra processors are left out to keep
	# the download and build small.
	set(GHIDRA_PROCESSORS x86 AARCH64 ARM MIPS PowerPC RISCV)
	set(GHIDRA_SLASPECS x86/x86 x86/x86-64 AARCH64/AARCH64 ARM/ARM8_le MIPS/mips32be MIPS/mips64be
		PowerPC/ppc_32_be PowerPC/ppc_64_be RISCV/riscv.lp64d RISCV/riscv.ilp32d)
	set(RYTE_DECOMPILER_SPECS ${CMAKE_BINARY_DIR}/decompiler)
	foreach(proc ${GHIDRA_PROCESSORS})
		file(GLOB spec_files ${ghidra_native_SOURCE_DIR}/src/Processors/${proc}/data/languages/*.ldefs
			${ghidra_native_SOURCE_DIR}/src/Processors/${proc}/data/languages/*.pspec
			${ghidra_native_SOURCE_DIR}/src/Processors/${proc}/data/languages/*.cspec)
		file(COPY ${spec_files} DESTINATION ${RYTE_DECOMPILER_SPECS}/${proc})
	endforeach()
	set(sla_files)
	foreach(spec ${GHIDRA_SLASPECS})
		get_filename_component(proc ${spec} DIRECTORY)
		get_filename_component(name ${spec} NAME)
		set(src ${ghidra_native_SOURCE_DIR}/src/Processors/${proc}/data/languages/${name}.slaspec)
		set(out ${RYTE_DECOMPILER_SPECS}/${proc}/${name}.sla)
		file(GLOB includes ${ghidra_native_SOURCE_DIR}/src/Processors/${proc}/data/languages/*.sinc)
		add_custom_command(OUTPUT ${out}
			COMMAND ryte-sleighc ${src} ${out}
			DEPENDS ryte-sleighc ${src} ${includes}
			COMMENT "Compiling the ${name} decompiler spec"
			VERBATIM)
		list(APPEND sla_files ${out})
	endforeach()
	add_custom_target(ryte-decompiler-specs ALL DEPENDS ${sla_files})
	add_dependencies(ryte ryte-decompile ryte-decompiler-specs)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_DECOMPILER=1)
	if(APPLE)
		add_custom_command(TARGET ryte POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ryte-decompile> $<TARGET_FILE_DIR:ryte>/
			COMMAND ${CMAKE_COMMAND} -E copy_directory ${RYTE_DECOMPILER_SPECS} $<TARGET_BUNDLE_CONTENT_DIR:ryte>/Resources/decompiler
			VERBATIM)
	else()
		install(TARGETS ryte-decompile RUNTIME DESTINATION bin)
		install(DIRECTORY ${RYTE_DECOMPILER_SPECS} DESTINATION bin)
	endif()
endif()

# ---------------------------------------------------------------------------
# Java decompilers: CFR and Vineflower jars, run with the user's own Java. They go to <build>/java
# (RYTE.app/Contents/Resources/java); the hashes pin the exact releases.
# ---------------------------------------------------------------------------
if(RYTE_JAVA_DECOMPILERS)
	set(RYTE_JAVA_JARS
		"cfr|https://github.com/leibnitz27/cfr/releases/download/0.152/cfr-0.152.jar|f686e8f3ded377d7bc87d216a90e9e9512df4156e75b06c655a16648ae8765b2"
		"vineflower|https://github.com/Vineflower/vineflower/releases/download/1.12.0/vineflower-1.12.0.jar|1dfcfe974395734fa467ce620661c7623d05ba83670de0529b1fbd63ff548b9d")
	foreach(entry ${RYTE_JAVA_JARS})
		string(REPLACE "|" ";" parts "${entry}")
		list(GET parts 0 name)
		list(GET parts 1 url)
		list(GET parts 2 hash)
		set(dest ${CMAKE_BINARY_DIR}/java/${name}.jar)
		if(NOT EXISTS ${dest})
			file(DOWNLOAD ${url} ${dest} EXPECTED_HASH SHA256=${hash} STATUS status TLS_VERIFY ON)
			list(GET status 0 code)
			if(NOT code EQUAL 0)
				file(REMOVE ${dest})
				message(FATAL_ERROR "Could not download ${url}: ${status} (or configure with -DRYTE_JAVA_DECOMPILERS=OFF)")
			endif()
		endif()
	endforeach()
	if(APPLE)
		add_custom_command(TARGET ryte POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/java $<TARGET_BUNDLE_CONTENT_DIR:ryte>/Resources/java
			VERBATIM)
	else()
		install(DIRECTORY ${CMAKE_BINARY_DIR}/java DESTINATION bin)
	endif()
endif()

# ---------------------------------------------------------------------------
# The terminal edition (cli/, Rust): the `ryte` command, built with cargo when it is installed.
# It goes to <build>/bin and, on macOS, RYTE.app/Contents/Helpers: a case-insensitive file
# system cannot hold RYTE and ryte in the same folder.
# ---------------------------------------------------------------------------
option(RYTE_CLI "Build the ryte terminal edition with cargo (Rust)" ON)
find_program(RYTE_CARGO cargo HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
if(RYTE_CLI AND RYTE_CARGO)
	set(RYTE_CLI_EXE ryte${CMAKE_EXECUTABLE_SUFFIX})
	set(RYTE_CLI_TARGET_DIR ${CMAKE_BINARY_DIR}/cli-target)
	if(CMAKE_BUILD_TYPE STREQUAL "Debug")
		set(RYTE_CLI_PROFILE debug)
		set(RYTE_CLI_FLAG "")
	else()
		set(RYTE_CLI_PROFILE release)
		set(RYTE_CLI_FLAG --release)
	endif()
	set(RYTE_CLI_CARGO ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${RYTE_CLI_TARGET_DIR}
		${RYTE_CARGO} build ${RYTE_CLI_FLAG} --manifest-path ${CMAKE_SOURCE_DIR}/cli/Cargo.toml)
	if(APPLE AND "arm64" IN_LIST CMAKE_OSX_ARCHITECTURES AND "x86_64" IN_LIST CMAKE_OSX_ARCHITECTURES)
		# Universal app: build both and merge (needs: rustup target add aarch64-apple-darwin x86_64-apple-darwin).
		add_custom_target(ryte-cli ALL
			COMMAND ${RYTE_CLI_CARGO} --target aarch64-apple-darwin
			COMMAND ${RYTE_CLI_CARGO} --target x86_64-apple-darwin
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/bin
			COMMAND lipo -create -output ${CMAKE_BINARY_DIR}/bin/ryte
				${RYTE_CLI_TARGET_DIR}/aarch64-apple-darwin/${RYTE_CLI_PROFILE}/ryte
				${RYTE_CLI_TARGET_DIR}/x86_64-apple-darwin/${RYTE_CLI_PROFILE}/ryte
			USES_TERMINAL VERBATIM)
	else()
		add_custom_target(ryte-cli ALL
			COMMAND ${RYTE_CLI_CARGO}
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/bin
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RYTE_CLI_TARGET_DIR}/${RYTE_CLI_PROFILE}/${RYTE_CLI_EXE} ${CMAKE_BINARY_DIR}/bin/${RYTE_CLI_EXE}
			USES_TERMINAL VERBATIM)
	endif()
	add_dependencies(ryte ryte-cli)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_CLI=1)
	if(APPLE)
		add_custom_command(TARGET ryte POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:ryte>/Helpers
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/bin/ryte $<TARGET_BUNDLE_CONTENT_DIR:ryte>/Helpers/ryte
			VERBATIM)
	else()
		install(PROGRAMS ${CMAKE_BINARY_DIR}/bin/${RYTE_CLI_EXE} DESTINATION bin)
	endif()
elseif(RYTE_CLI)
	message(STATUS "cargo not found: the ryte terminal edition is not built (get Rust from https://rustup.rs)")
endif()

# ---------------------------------------------------------------------------
qt_add_resources(ryte "native_tools" PREFIX "/native" BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/native
	FILES ${CMAKE_CURRENT_SOURCE_DIR}/resources/native/hotswap.py ${CMAKE_CURRENT_SOURCE_DIR}/resources/native/trace_archive.py ${CMAKE_CURRENT_SOURCE_DIR}/resources/native/ncu_source.py)

# UI translations: translations/ryte_<lang>.ts -> :/i18n/ryte_<lang>.qm
# Add a language by adding a .ts file; the app discovers it at runtime.
# ---------------------------------------------------------------------------
file(GLOB RYTE_TS_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/translations/ryte_*.ts)
list(FILTER RYTE_TS_FILES EXCLUDE REGEX "ryte_en[.]ts$")
qt_add_translations(TARGETS ryte
	TS_FILES ${RYTE_TS_FILES}
	PLURALS_TS_FILE ${CMAKE_CURRENT_SOURCE_DIR}/translations/ryte_en.ts
	RESOURCE_PREFIX /i18n
	LUPDATE_OPTIONS -no-obsolete -locations none)

# Qt's own strings (standard dialogs and buttons) for every shipped language.
# Qt says where it installed them (Homebrew: share/qt/translations); the old guess stays as a fallback.
get_filename_component(RYTE_QT_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)
set(RYTE_QT_TRANSLATIONS "${RYTE_QT_PREFIX}/translations")
if(DEFINED QT6_INSTALL_PREFIX AND DEFINED QT6_INSTALL_TRANSLATIONS AND EXISTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}")
	set(RYTE_QT_TRANSLATIONS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}")
endif()
set(RYTE_QT_QM_FILES)
foreach(ts ${RYTE_TS_FILES})
	get_filename_component(ts_name ${ts} NAME_WE)
	string(REPLACE "ryte_" "" lang ${ts_name})
	if(EXISTS "${RYTE_QT_TRANSLATIONS}/qtbase_${lang}.qm")
		list(APPEND RYTE_QT_QM_FILES "${RYTE_QT_TRANSLATIONS}/qtbase_${lang}.qm")
	endif()
endforeach()
message(STATUS "Qt translations: ${RYTE_QT_TRANSLATIONS} (${RYTE_QT_QM_FILES})")
if(RYTE_QT_QM_FILES)
	qt_add_resources(ryte "qt_translations"
		PREFIX "/i18n"
		BASE "${RYTE_QT_TRANSLATIONS}"
		FILES ${RYTE_QT_QM_FILES})
endif()

# Windows installer (RYTE-Setup.exe), built with scripts/package-windows.ps1.
if(WIN32 AND MSVC)
	option(RYTE_INSTALLER "Build the RYTE-Setup.exe installer tools" ON)
	if(RYTE_INSTALLER)
		add_subdirectory(installer)
	endif()
endif()

install(TARGETS ryte
	BUNDLE DESTINATION .
	RUNTIME DESTINATION bin)

# ---------------------------------------------------------------------------
# Release size & dead-code optimization (keeps all features intact)
# ---------------------------------------------------------------------------
if(APPLE AND NOT MSVC)
	set(_ryte_opt_targets ryte ryte_completion ryte_ksyntaxhighlighting)
	if(TARGET ryte_woff2)
		list(APPEND _ryte_opt_targets ryte_woff2 brotlidec brotlicommon)
	endif()
	if(TARGET capstone)
		list(APPEND _ryte_opt_targets capstone)
	endif()
	if(TARGET ryte_quickjs)
		list(APPEND _ryte_opt_targets ryte_quickjs ryte-exthost)
	endif()
	if(TARGET ryte_ghidra_core)
		list(APPEND _ryte_opt_targets ryte_ghidra_core ryte-decompile)
	endif()
	foreach(_t IN LISTS _ryte_opt_targets)
		if(TARGET ${_t})
			target_compile_options(${_t} PRIVATE $<$<NOT:$<CONFIG:Debug>>:-Oz -flto=thin -fvisibility=hidden -ffunction-sections -fdata-sections>)
		endif()
	endforeach()
	foreach(_exe IN ITEMS ryte ryte-exthost ryte-decompile)
		if(TARGET ${_exe})
			target_link_options(${_exe} PRIVATE $<$<NOT:$<CONFIG:Debug>>:-Oz -flto=thin -Wl,-dead_strip>)
			if(_exe STREQUAL "ryte")
				add_custom_command(TARGET ${_exe} POST_BUILD
					COMMAND $<$<NOT:$<CONFIG:Debug>>:strip> $<$<NOT:$<CONFIG:Debug>>:-x> $<$<NOT:$<CONFIG:Debug>>:$<TARGET_FILE:${_exe}>>
					VERBATIM)
			else()
				add_custom_command(TARGET ${_exe} POST_BUILD
					COMMAND $<$<NOT:$<CONFIG:Debug>>:strip> $<$<NOT:$<CONFIG:Debug>>:$<TARGET_FILE:${_exe}>>
					VERBATIM)
			endif()
		endif()
	endforeach()
endif()

# ---------------------------------------------------------------------------
# Unit tests: ctest --test-dir build/<os>/<preset> --output-on-failure
# ---------------------------------------------------------------------------
if(RYTE_TESTS AND TARGET Qt6::Test)
	enable_testing()
	add_subdirectory(tests)
	# The whole app driven by the keyboard and the Command Console only (tests/e2e).
	add_test(NAME e2e_keyboard_only COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ryte> -DSCRIPT=${CMAKE_SOURCE_DIR}/tests/e2e/keyboard-only.rytetest
		-DWORK=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/e2e/run.cmake)
	set_tests_properties(e2e_keyboard_only PROPERTIES TIMEOUT 180)
	# The Log Center from the Command Console, and what it leaves in the logs folder.
	add_test(NAME e2e_log_center COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:ryte> -DSCRIPT=${CMAKE_SOURCE_DIR}/tests/e2e/log-center.rytetest
		-P ${CMAKE_SOURCE_DIR}/tests/e2e/log-center.cmake)
	set_tests_properties(e2e_log_center PROPERTIES TIMEOUT 200)
	# The AI's own hidden RYTE through ryte-mcp (AgentScreen): start, keys, typing, pictures, stop.
	find_package(Python3 QUIET COMPONENTS Interpreter)
	if(Python3_FOUND)
		add_test(NAME e2e_agent_screen COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/e2e/agent_screen.py $<TARGET_FILE_DIR:ryte>/ryte-mcp ${CMAKE_SOURCE_DIR}/tests/e2e)
		set_tests_properties(e2e_agent_screen PROPERTIES TIMEOUT 120 RESOURCE_LOCK ryte_gui_test_settings)
	endif()
	# Both E2E apps use Qt's shared test settings; do not race session/extension preferences.
	set_tests_properties(e2e_keyboard_only e2e_log_center PROPERTIES RESOURCE_LOCK ryte_gui_test_settings)
endif()

# Last of ryte's post-build steps (strip above changes the binary): sign the bundle so macOS keeps the user's
# Screen Recording and Accessibility permission (the AI plays programs, AgentDisplay) across rebuilds.
if(APPLE)
	add_custom_command(TARGET ryte POST_BUILD
		COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_BUNDLE_DIR:ryte> -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/sign-macos-helpers.cmake
		COMMAND codesign --force --sign - --identifier io.github.korscripterdev.ryte "-r=designated => identifier \"io.github.korscripterdev.ryte\"" $<TARGET_BUNDLE_DIR:ryte>
		VERBATIM)
endif()
