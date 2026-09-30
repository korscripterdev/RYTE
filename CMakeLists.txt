cmake_minimum_required(VERSION 3.21)

project(RYTE
	VERSION 0.1.0
	DESCRIPTION "RYTE - a fast, native code editor"
	LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(RYTE_WOFF2 "Fetch brotli + woff2 to support .woff2 fonts in the font viewer" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Svg Concurrent)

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

set(RYTE_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources/ryte.qrc)

if(WIN32)
	set(RYTE_PLATFORM_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources/app/ryte.rc)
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
	QT_NO_KEYWORDS_DEPRECATED)

target_link_libraries(ryte PRIVATE
	Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Svg Qt6::Concurrent
	ryte_ksyntaxhighlighting)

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
file(GLOB RYTE_SNIPPETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/snippets/*.json)
qt_add_resources(ryte "ryte_snippets"
	PREFIX "/snippets"
	BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/snippets
	FILES ${RYTE_SNIPPETS})

if(RYTE_WOFF2)
	target_link_libraries(ryte PRIVATE ryte_woff2 brotlidec)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_WOFF2=1)
endif()

if(WIN32)
	target_link_libraries(ryte PRIVATE dwmapi)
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

install(TARGETS ryte
	BUNDLE DESTINATION .
	RUNTIME DESTINATION bin)
