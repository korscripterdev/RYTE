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
	Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Svg Qt6::Concurrent)

if(RYTE_WOFF2)
	target_link_libraries(ryte PRIVATE ryte_woff2 brotlidec)
	target_compile_definitions(ryte PRIVATE RYTE_HAS_WOFF2=1)
endif()

if(WIN32)
	target_link_libraries(ryte PRIVATE dwmapi)
endif()

if(MSVC)
	target_compile_options(ryte PRIVATE /W3 /utf-8 /permissive-)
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
