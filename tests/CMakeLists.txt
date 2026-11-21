# Unit tests for RYTE's pure logic (parsers, text algorithms, project scanning).
# Each test compiles only the sources it needs, so the tests build in seconds and don't need
# the whole application. Run them with: ctest --test-dir build/<os>/<preset> --output-on-failure

set(RYTE_SRC ${CMAKE_SOURCE_DIR}/src)

function(ryte_add_test name)
	cmake_parse_arguments(T "" "" "SOURCES;LIBS" ${ARGN})
	qt_add_executable(${name} ${name}.cpp ${T_SOURCES})
	set_target_properties(${name} PROPERTIES MACOSX_BUNDLE OFF WIN32_EXECUTABLE OFF)
	target_include_directories(${name} PRIVATE ${RYTE_SRC})
	target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Test ${T_LIBS})
	if(MSVC)
		target_compile_options(${name} PRIVATE /W3 /utf-8 /permissive-)
	endif()
	add_test(NAME ${name} COMMAND ${name})
	set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

ryte_add_test(tst_dataparsers SOURCES
	${RYTE_SRC}/data/CsvData.cpp
	${RYTE_SRC}/data/JsonNode.cpp
	${RYTE_SRC}/http/HttpRequest.cpp
	${RYTE_SRC}/git/GitGraphLayout.cpp)

set(RYTE_TEXT_LIBS Qt6::Gui)
if(APPLE)
	list(APPEND RYTE_TEXT_LIBS iconv)
endif()
ryte_add_test(tst_text SOURCES
	${RYTE_SRC}/core/Diff.cpp
	${RYTE_SRC}/core/Hangul.cpp
	${RYTE_SRC}/editor/Fuzzy.cpp
	${RYTE_SRC}/editor/Emmet.cpp
	${RYTE_SRC}/editor/CssColor.cpp
	${RYTE_SRC}/editor/JsonToCode.cpp
	${RYTE_SRC}/core/TextCodec.cpp
	LIBS ${RYTE_TEXT_LIBS})

ryte_add_test(tst_project SOURCES
	${RYTE_SRC}/project/ProjectScripts.cpp
	${RYTE_SRC}/core/EditorConfig.cpp
	${RYTE_SRC}/core/Tasks.cpp
	${RYTE_SRC}/debug/LaunchConfig.cpp
	${RYTE_SRC}/project/RyProject.cpp
	${RYTE_SRC}/project/Snapshots.cpp
	${RYTE_SRC}/project/RyPack.cpp
	${RYTE_SRC}/core/ProblemMatchers.cpp
	${RYTE_SRC}/core/ProblemExplain.cpp)

ryte_add_test(tst_github SOURCES
	${RYTE_SRC}/git/GitHub.cpp
	${RYTE_SRC}/core/Updates.cpp
	${RYTE_SRC}/core/Env.cpp
	LIBS Qt6::Network)

ryte_add_test(tst_security SOURCES
	${RYTE_SRC}/security/SecretScanner.cpp
	${RYTE_SRC}/security/CodeRules.cpp
	${RYTE_SRC}/security/Dependencies.cpp
	LIBS Qt6::Network)

ryte_add_test(tst_textmate SOURCES
	textmate_fixtures.cpp
	${RYTE_SRC}/editor/TextMate.cpp)

ryte_add_test(tst_icontheme SOURCES
	${RYTE_SRC}/theme/FileIconDefinitions.cpp
	LIBS Qt6::Gui)

ryte_add_test(tst_binary SOURCES
	${RYTE_SRC}/reverse/BinaryFile.cpp
	${RYTE_SRC}/reverse/Disassembler.cpp
	${RYTE_SRC}/reverse/Decompiler.cpp)
if(RYTE_DISASM)
	target_link_libraries(tst_binary PRIVATE capstone::capstone)
	target_compile_definitions(tst_binary PRIVATE RYTE_HAS_DISASM=1)
endif()

set(RYTE_AI_LIBS)
if(WIN32)
	list(APPEND RYTE_AI_LIBS advapi32)
endif()
ryte_add_test(tst_ai SOURCES
	${RYTE_SRC}/ai/AiProtocol.cpp
	${RYTE_SRC}/ai/AiSkills.cpp
	${RYTE_SRC}/core/Secrets.cpp
	LIBS ${RYTE_AI_LIBS})

# The offline completion engine is its own library (Qt Core only).
ryte_add_test(tst_completion LIBS ryte_completion)

# tst_aiactions.cpp was removed from the tree; the test comes back when the file does.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tst_aiactions.cpp)
	ryte_add_test(tst_aiactions SOURCES
		${RYTE_SRC}/ai/AiPermissions.cpp
		${RYTE_SRC}/ai/AiActions.cpp)
endif()

ryte_add_test(tst_assets SOURCES
	${RYTE_SRC}/project/AssetCheck.cpp
	${RYTE_SRC}/web/ShaderSource.cpp
	${RYTE_SRC}/reverse/CompilerOutput.cpp
	${RYTE_SRC}/studio/PixelOps.cpp
	${RYTE_SRC}/studio/PixelDoc.cpp
	${RYTE_SRC}/studio/Flow.cpp
	${RYTE_SRC}/core/Zip.cpp
	${RYTE_SRC}/office/OfficeDoc.cpp
	${RYTE_SRC}/office/Mesh.cpp
	${RYTE_SRC}/office/Dxf.cpp
	${RYTE_SRC}/office/Audio.cpp
	${RYTE_SRC}/android/Adb.cpp
	${RYTE_SRC}/core/Env.cpp
	${RYTE_SRC}/studio/UiDocument.cpp
	LIBS Qt6::Gui)
