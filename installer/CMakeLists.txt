# RYTE-Setup.exe for Windows (see scripts/package-windows.ps1):
#   ryte_setup_stub  small Win32 front end, static C runtime (runs on a clean Windows)
#   ryte_installer   the RYTE-style setup / uninstall window (Qt Widgets)
#   ryte_pack        build tool that joins the stub, the installer kit and RYTE

set(RYTE_PAK ${CMAKE_CURRENT_SOURCE_DIR}/common/Pak.cpp ${CMAKE_CURRENT_SOURCE_DIR}/common/Pak.h)

add_executable(ryte_setup_stub WIN32
	stub/main.cpp
	stub/stub.rc
	stub/stub.manifest
	${RYTE_PAK})
target_compile_definitions(ryte_setup_stub PRIVATE UNICODE _UNICODE
	RYTE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} RYTE_VERSION_MINOR=${PROJECT_VERSION_MINOR} RYTE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
	RYTE_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(ryte_setup_stub PRIVATE Cabinet dwmapi shell32 user32 gdi32)
target_compile_options(ryte_setup_stub PRIVATE /utf-8 /W3)
set_target_properties(ryte_setup_stub PROPERTIES
	OUTPUT_NAME "RYTE-Setup-stub"
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(ryte_pack pack/main.cpp ${RYTE_PAK})
target_compile_definitions(ryte_pack PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(ryte_pack PRIVATE Cabinet)
target_compile_options(ryte_pack PRIVATE /utf-8 /W3)
set_target_properties(ryte_pack PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Resources for the installer window: strings, the interface font and the logo.
configure_file(${PROJECT_SOURCE_DIR}/resources/fonts/suite-variable.ttf ${CMAKE_CURRENT_BINARY_DIR}/res/suite-variable.ttf COPYONLY)
configure_file(${PROJECT_SOURCE_DIR}/resources/fonts/SUITE-OFL.txt ${CMAKE_CURRENT_BINARY_DIR}/res/SUITE-OFL.txt COPYONLY)
configure_file(${PROJECT_SOURCE_DIR}/resources/app/ryte.png ${CMAKE_CURRENT_BINARY_DIR}/res/ryte.png COPYONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/app/strings.json ${CMAKE_CURRENT_BINARY_DIR}/res/strings.json COPYONLY)

qt_add_executable(ryte_installer WIN32
	app/main.cpp
	app/Setup.cpp app/Setup.h
	app/SetupWindow.cpp app/SetupWindow.h
	app/Strings.cpp app/Strings.h
	app/installer.rc
	${RYTE_PAK})
qt_add_resources(ryte_installer "installer_resources" BIG_RESOURCES
	PREFIX "/"
	BASE ${CMAKE_CURRENT_BINARY_DIR}/res
	FILES ${CMAKE_CURRENT_BINARY_DIR}/res/suite-variable.ttf ${CMAKE_CURRENT_BINARY_DIR}/res/SUITE-OFL.txt ${CMAKE_CURRENT_BINARY_DIR}/res/ryte.png ${CMAKE_CURRENT_BINARY_DIR}/res/strings.json)
target_compile_definitions(ryte_installer PRIVATE UNICODE _UNICODE RYTE_VERSION="${PROJECT_VERSION}")
target_link_libraries(ryte_installer PRIVATE Qt6::Widgets Cabinet shell32 ole32 advapi32 user32)
target_compile_options(ryte_installer PRIVATE /W3 /utf-8 /permissive-)
set_target_properties(ryte_installer PROPERTIES OUTPUT_NAME "RYTE-Installer")
