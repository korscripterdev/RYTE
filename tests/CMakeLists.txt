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
	${RYTE_SRC}/core/ContentLength.cpp
	${RYTE_SRC}/data/JsonNode.cpp
	${RYTE_SRC}/http/HttpRequest.cpp
	${RYTE_SRC}/core/EnvProfiles.cpp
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
	${RYTE_SRC}/editor/ListNumbering.cpp
	${RYTE_SRC}/core/TextCodec.cpp
	LIBS ${RYTE_TEXT_LIBS})

ryte_add_test(tst_project SOURCES
	${RYTE_SRC}/testing/JUnit.cpp
	${RYTE_SRC}/project/ProjectScripts.cpp
	${RYTE_SRC}/core/EditorConfig.cpp
	${RYTE_SRC}/core/Tasks.cpp
	${RYTE_SRC}/debug/LaunchConfig.cpp
	${RYTE_SRC}/project/RyProject.cpp
	${RYTE_SRC}/project/Snapshots.cpp
	${RYTE_SRC}/project/RyPack.cpp
	${RYTE_SRC}/core/ProblemMatchers.cpp
	${RYTE_SRC}/core/ProblemExplain.cpp)

ryte_add_test(tst_shadergraph SOURCES
	${RYTE_SRC}/studio/shader/ShaderGraph.cpp)

ryte_add_test(tst_memoryscan SOURCES
	${RYTE_SRC}/reverse/MemoryScan.cpp
	${RYTE_SRC}/reverse/PointerScan.cpp)

ryte_add_test(tst_forensic SOURCES
	${RYTE_SRC}/forensic/HashId.cpp
	${RYTE_SRC}/forensic/JwtScan.cpp
	${RYTE_SRC}/forensic/LogScan.cpp
	${RYTE_SRC}/forensic/YaraScan.cpp)

ryte_add_test(tst_websec SOURCES
	${RYTE_SRC}/websec/XssScan.cpp
	${RYTE_SRC}/websec/SqlScan.cpp
	${RYTE_SRC}/websec/ExposeScan.cpp
	${RYTE_SRC}/websec/InjectScan.cpp
	${RYTE_SRC}/websec/MisconfigScan.cpp
	${RYTE_SRC}/security/SecretScanner.cpp
	LIBS Qt6::Network)

ryte_add_test(tst_commands SOURCES
	${RYTE_SRC}/core/CommandLine.cpp)
target_compile_definitions(tst_commands PRIVATE RYTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

ryte_add_test(tst_github SOURCES
	${RYTE_SRC}/git/GitHub.cpp
	${RYTE_SRC}/core/Updates.cpp
	${RYTE_SRC}/core/Env.cpp
	${RYTE_SRC}/remote/Remote.cpp
	LIBS Qt6::Network Qt6::Concurrent)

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
	${RYTE_SRC}/reverse/Decompiler.cpp
	${RYTE_SRC}/reverse/FunctionScanner.cpp
	${RYTE_SRC}/reverse/AnalysisDb.cpp
	${RYTE_SRC}/reverse/Signatures.cpp
	${RYTE_SRC}/reverse/BinaryDiff.cpp
	${RYTE_SRC}/core/Diff.cpp
	${RYTE_SRC}/osdev/OsDev.cpp)
if(RYTE_DISASM)
	target_link_libraries(tst_binary PRIVATE capstone::capstone)
	target_compile_definitions(tst_binary PRIVATE RYTE_HAS_DISASM=1)
endif()

if(RYTE_DISASM)
	ryte_add_test(tst_emulator SOURCES ${RYTE_SRC}/reverse/Emulator.cpp ${RYTE_SRC}/reverse/Disassembler.cpp)
	target_link_libraries(tst_emulator PRIVATE capstone::capstone)
	target_compile_definitions(tst_emulator PRIVATE RYTE_HAS_DISASM=1)
	target_include_directories(tst_emulator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endif()

set(RYTE_AI_LIBS)
if(WIN32)
	list(APPEND RYTE_AI_LIBS advapi32)
endif()
ryte_add_test(tst_agentworkspace SOURCES ${RYTE_SRC}/ai/AgentWorkspaceData.cpp)

ryte_add_test(tst_ai SOURCES
	${RYTE_SRC}/ai/AiProtocol.cpp
	${RYTE_SRC}/ai/AiSkills.cpp
	${RYTE_SRC}/core/Secrets.cpp
	${RYTE_SRC}/ai/AiCli.cpp
	${RYTE_SRC}/core/Env.cpp
	LIBS ${RYTE_AI_LIBS} Qt6::Concurrent)

# The offline completion engine is its own library (Qt Core only).
ryte_add_test(tst_completion LIBS ryte_completion)

ryte_add_test(tst_aipermissions SOURCES
	${RYTE_SRC}/ai/AiPermissions.cpp
	${RYTE_SRC}/core/Settings.cpp
	${RYTE_SRC}/core/Workspace.cpp)

ryte_add_test(tst_envprofiles SOURCES ${RYTE_SRC}/core/EnvProfiles.cpp ${RYTE_SRC}/http/HttpRequest.cpp)
ryte_add_test(tst_commitchecks SOURCES ${RYTE_SRC}/git/CommitChecks.cpp)
ryte_add_test(tst_logfilter SOURCES ${RYTE_SRC}/logview/LogFilter.cpp)
ryte_add_test(tst_ports SOURCES ${RYTE_SRC}/ports/Ports.cpp ${RYTE_SRC}/core/Env.cpp LIBS Qt6::Concurrent)

ryte_add_test(tst_airytetools SOURCES
	${RYTE_SRC}/ai/AiRyteTools.cpp
	${RYTE_SRC}/editor/TextTools.cpp
	${RYTE_SRC}/editor/ListNumbering.cpp
	${RYTE_SRC}/core/Settings.cpp
	${RYTE_SRC}/core/Workspace.cpp
	${RYTE_SRC}/reverse/BinaryFile.cpp
	${RYTE_SRC}/reverse/Disassembler.cpp
	${RYTE_SRC}/studio/home/HackProject.cpp)
if(RYTE_DISASM)
	target_link_libraries(tst_airytetools PRIVATE capstone::capstone)
	target_compile_definitions(tst_airytetools PRIVATE RYTE_HAS_DISASM=1)
endif()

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
	${RYTE_SRC}/studio/pixel/PixelOps.cpp
	${RYTE_SRC}/studio/pixel/PixelDoc.cpp
	${RYTE_SRC}/studio/flow/Flow.cpp
	${RYTE_SRC}/studio/flow/FlowExpression.cpp
	${RYTE_SRC}/studio/flow/FlowRunner.cpp
	${RYTE_SRC}/studio/flow/FlowBlocks.cpp
	${RYTE_SRC}/core/Zip.cpp
	${RYTE_SRC}/core/Aes.cpp
	${RYTE_SRC}/office/viewers/OfficeDoc.cpp
	${RYTE_SRC}/office/viewers/OfficeDocText.cpp
	${RYTE_SRC}/office/viewers/OfficeDocHwp.cpp
	${RYTE_SRC}/office/viewers/OfficeDocSheets.cpp
	${RYTE_SRC}/office/model3d/Mesh.cpp
	${RYTE_SRC}/office/cad/Dxf.cpp
	${RYTE_SRC}/media/audio/Audio.cpp
	${RYTE_SRC}/android/Adb.cpp
	${RYTE_SRC}/core/Env.cpp
	${RYTE_SRC}/studio/ui/UiDocument.cpp
	${RYTE_SRC}/studio/ui/UiDocumentExport.cpp
	${RYTE_SRC}/studio/ui/UiDocumentLayout.cpp
	LIBS Qt6::Gui Qt6::Concurrent)

ryte_add_test(tst_office SOURCES
	${RYTE_SRC}/core/Archives.cpp
	${RYTE_SRC}/core/Packager.cpp
	${RYTE_SRC}/studio/vector/VectorPath.cpp
	${RYTE_SRC}/core/Zip.cpp
	${RYTE_SRC}/core/Aes.cpp
	${RYTE_SRC}/office/viewers/OfficeDoc.cpp
	${RYTE_SRC}/office/viewers/OfficeDocText.cpp
	${RYTE_SRC}/office/viewers/OfficeDocHwp.cpp
	${RYTE_SRC}/office/viewers/OfficeDocSheets.cpp
	${RYTE_SRC}/office/viewers/LegacyOffice.cpp
	${RYTE_SRC}/office/document/DocxIO.cpp
	${RYTE_SRC}/office/document/DocxReader.cpp
	${RYTE_SRC}/office/document/DocxWriter.cpp
	${RYTE_SRC}/office/sheet/Formula.cpp
	${RYTE_SRC}/office/sheet/FormulaLexer.cpp
	${RYTE_SRC}/office/sheet/FormulaValues.cpp
	${RYTE_SRC}/office/sheet/FormulaFunctions.cpp
	${RYTE_SRC}/office/sheet/FormulaMath.cpp
	${RYTE_SRC}/office/sheet/FormulaStatistics.cpp
	${RYTE_SRC}/office/sheet/FormulaLogic.cpp
	${RYTE_SRC}/office/sheet/FormulaLookup.cpp
	${RYTE_SRC}/office/sheet/FormulaText.cpp
	${RYTE_SRC}/office/sheet/FormulaDates.cpp
	${RYTE_SRC}/office/sheet/FormulaFinance.cpp
	${RYTE_SRC}/office/sheet/Workbook.cpp
	${RYTE_SRC}/office/sheet/WorkbookFormat.cpp
	${RYTE_SRC}/office/sheet/WorkbookCsv.cpp
	${RYTE_SRC}/office/sheet/WorkbookXlsx.cpp
	${RYTE_SRC}/office/model3d/Mesh.cpp
	${RYTE_SRC}/office/model3d/Scene3D.cpp
	${RYTE_SRC}/office/model3d/Scene3DGltf.cpp
	${RYTE_SRC}/office/model3d/Scene3DFbx.cpp
	${RYTE_SRC}/office/model3d/Scene3DFiles.cpp
	${RYTE_SRC}/office/model3d/Scene3DRender.cpp
	${RYTE_SRC}/office/cad/Dxf.cpp
	${RYTE_SRC}/office/cad/DxfEdit.cpp
	${RYTE_SRC}/office/slides/Presentation.cpp
	${RYTE_SRC}/office/slides/PresentationPptxRead.cpp
	${RYTE_SRC}/office/slides/PresentationPptxWrite.cpp
	${RYTE_SRC}/office/slides/PresentationRender.cpp
	${RYTE_SRC}/studio/pixel/PhotoOps.cpp
	LIBS Qt6::Gui Qt6::Xml)

ryte_add_test(tst_media SOURCES
	${RYTE_SRC}/media/audio/AudioDsp.cpp
	${RYTE_SRC}/media/audio/AudioDspFiles.cpp
	${RYTE_SRC}/media/audio/AudioDspEdit.cpp
	${RYTE_SRC}/media/audio/AudioDspEffects.cpp
	${RYTE_SRC}/media/audio/AudioDspNoise.cpp
	${RYTE_SRC}/media/audio/AudioDspAnalysis.cpp
	${RYTE_SRC}/media/codec/MediaInfo.cpp
	${RYTE_SRC}/media/codec/MediaProbe.cpp
	${RYTE_SRC}/media/codec/AudioDecoder.cpp
	${RYTE_SRC}/media/codec/AudioEncoder.cpp
	${RYTE_SRC}/media/codec/MediaWriter.cpp
	${RYTE_SRC}/media/codec/FfmpegFallback.cpp
	${RYTE_SRC}/media/codec/VideoFrameReader.cpp
	${RYTE_SRC}/media/video/VideoProject.cpp
	${RYTE_SRC}/media/video/VideoCompositor.cpp
	${RYTE_SRC}/media/video/VideoAudioMix.cpp
	${RYTE_SRC}/media/video/VideoRenderer.cpp
	${RYTE_SRC}/studio/pixel/PhotoOps.cpp
	${RYTE_SRC}/studio/pixel/PixelDoc.cpp
	${RYTE_SRC}/studio/pixel/PixelOps.cpp
	LIBS Qt6::Gui Qt6::Multimedia Qt6::Network)

find_package(Qt6 QUIET COMPONENTS Qml)
if(TARGET Qt6::Qml)
	ryte_add_test(tst_game SOURCES
		${RYTE_SRC}/studio/game/GameRuntime.cpp
		${RYTE_SRC}/studio/game/GameExport.cpp
		${RYTE_SRC}/core/Zip.cpp
		${RYTE_SRC}/core/Aes.cpp
		LIBS Qt6::Gui Qt6::Qml)
	target_compile_definitions(tst_game PRIVATE RYTE_HAS_QML=1)
	qt_add_resources(tst_game "engine" PREFIX "/engine" BASE ${CMAKE_SOURCE_DIR}/resources/engine FILES ${CMAKE_SOURCE_DIR}/resources/engine/ryte-engine.js)
endif()

# The Log Center: engine, files, crash reports, reading, searching, exporting.
set(RYTE_LOG_LIBS)
if(WIN32)
	list(APPEND RYTE_LOG_LIBS advapi32 dbghelp psapi)
endif()
ryte_add_test(tst_logging SOURCES
	${RYTE_SRC}/log/Log.cpp
	${RYTE_SRC}/log/LogTypes.cpp
	${RYTE_SRC}/log/LogCategories.cpp
	${RYTE_SRC}/log/LogRedactor.cpp
	${RYTE_SRC}/log/LogEngine.cpp
	${RYTE_SRC}/log/LogStorage.cpp
	${RYTE_SRC}/log/LogReader.cpp
	${RYTE_SRC}/log/LogExport.cpp
	${RYTE_SRC}/log/LogDiagnostics.cpp
	${RYTE_SRC}/log/CrashHandler.cpp
	${RYTE_SRC}/log/StackTrace.cpp
	${RYTE_SRC}/core/Secrets.cpp
	${RYTE_SRC}/core/Zip.cpp
	${RYTE_SRC}/core/Aes.cpp
	LIBS ${RYTE_LOG_LIBS})
set_tests_properties(tst_logging PROPERTIES TIMEOUT 600)

ryte_add_test(tst_notebook SOURCES
	${RYTE_SRC}/notebook/Notebook.cpp
	${RYTE_SRC}/notebook/NotebookKernel.cpp)
ryte_add_test(tst_profiler SOURCES
	${RYTE_SRC}/profiler/Profile.cpp
	${RYTE_SRC}/profiler/ProfileRunner.cpp)

ryte_add_test(tst_coverage SOURCES ${RYTE_SRC}/coverage/Coverage.cpp)

ryte_add_test(tst_dbclient SOURCES ${RYTE_SRC}/dbclient/DbClient.cpp ${RYTE_SRC}/data/CsvData.cpp)

ryte_add_test(tst_docker SOURCES ${RYTE_SRC}/docker/Docker.cpp)

ryte_add_test(tst_devcontainer SOURCES ${RYTE_SRC}/docker/DevContainer.cpp)

ryte_add_test(tst_remotesync SOURCES ${RYTE_SRC}/remote/RemoteSync.cpp ${RYTE_SRC}/remote/Remote.cpp)

ryte_add_test(tst_exectarget SOURCES ${RYTE_SRC}/remote/ExecTarget.cpp ${RYTE_SRC}/remote/RemoteSync.cpp ${RYTE_SRC}/remote/Remote.cpp)

ryte_add_test(tst_lspremote SOURCES ${RYTE_SRC}/lsp/LspClient.cpp ${RYTE_SRC}/core/ContentLength.cpp
	${RYTE_SRC}/remote/ExecTarget.cpp ${RYTE_SRC}/remote/RemoteSync.cpp ${RYTE_SRC}/remote/Remote.cpp)
target_compile_definitions(tst_lspremote PRIVATE RYTE_VERSION="test")

ryte_add_test(tst_unitycollab SOURCES ${RYTE_SRC}/collab/Collab.cpp ${RYTE_SRC}/collab/TextOperation.cpp
	${RYTE_SRC}/collab/UnityProject.cpp ${RYTE_SRC}/collab/UnityCollab.cpp ${RYTE_SRC}/collab/CollabSettingsDialog.cpp LIBS Qt6::Widgets Qt6::Network Qt6::Concurrent)

ryte_add_test(tst_collab SOURCES ${RYTE_SRC}/collab/TextOperation.cpp ${RYTE_SRC}/collab/Collab.cpp LIBS Qt6::Gui Qt6::Network)

ryte_add_test(tst_collabdebate SOURCES ${RYTE_SRC}/collab/TextOperation.cpp ${RYTE_SRC}/collab/Collab.cpp
	${RYTE_SRC}/collab/CollabDebate.cpp ${RYTE_SRC}/collab/CollabCliAgent.cpp
	${RYTE_SRC}/ai/AgentWorkspaceData.cpp ${RYTE_SRC}/core/Env.cpp ${RYTE_SRC}/ai/AiProtocol.cpp
	LIBS Qt6::Gui Qt6::Network Qt6::Concurrent)

ryte_add_test(tst_pcap SOURCES ${RYTE_SRC}/pcap/Pcap.cpp LIBS Qt6::Network)

ryte_add_test(tst_devkits SOURCES ${RYTE_SRC}/core/Yaml.cpp ${RYTE_SRC}/http/ApiSpec.cpp ${RYTE_SRC}/cron/Cron.cpp
	${RYTE_SRC}/sbom/Sbom.cpp ${RYTE_SRC}/translate/TranslationFiles.cpp ${RYTE_SRC}/codemap/CodeMap.cpp
	${RYTE_SRC}/loadtest/LoadTest.cpp LIBS Qt6::Network Qt6::Xml)
ryte_add_test(tst_lab SOURCES ${RYTE_SRC}/plot/Expr.cpp ${RYTE_SRC}/trace/Trace.cpp ${RYTE_SRC}/studio/home/DevProject.cpp)

if(TARGET Qt6::WebEngineWidgets)
	ryte_add_test(tst_rtc SOURCES ${RYTE_SRC}/collab/RtcTunnel.cpp ${RYTE_SRC}/collab/Collab.cpp
		${RYTE_SRC}/collab/TextOperation.cpp LIBS Qt6::WebEngineWidgets Qt6::Network)
	target_compile_definitions(tst_rtc PRIVATE RYTE_HAS_WEBENGINE=1)
	# Both peers are in this test process. Hosted runners cannot reliably resolve
	# Chromium's .local ICE hostnames, so use direct host candidates for this test.
	set_tests_properties(tst_rtc PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_DISABLE_SANDBOX=1;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --disable-features=WebRtcHideLocalIpsWithMdns")
endif()

ryte_add_test(tst_advanced SOURCES ${RYTE_SRC}/studio/game/LogicGraph.cpp ${RYTE_SRC}/codemap/CodeMap.cpp
	${RYTE_SRC}/codemap/CompilerMap.cpp ${RYTE_SRC}/profiler/GpuProfile.cpp ${RYTE_SRC}/data/CsvData.cpp
	${RYTE_SRC}/sbom/Sbom.cpp ${RYTE_SRC}/ports/Ports.cpp ${RYTE_SRC}/core/Env.cpp ${RYTE_SRC}/http/ApiSpec.cpp ${RYTE_SRC}/core/Yaml.cpp
	LIBS Qt6::Xml Qt6::Concurrent)
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
	add_test(NAME tst_native_tools COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_native_tools.py)
endif()

ryte_add_test(tst_hotreload SOURCES ${RYTE_SRC}/reload/HotReload.cpp ${RYTE_SRC}/core/Env.cpp ${RYTE_SRC}/ai/AiCli.cpp LIBS Qt6::Concurrent)
qt_add_resources(tst_hotreload "native_hot_fixture" PREFIX "/native" BASE ${CMAKE_SOURCE_DIR}/resources/native FILES ${CMAKE_SOURCE_DIR}/resources/native/hotswap.py)
if(Python3_Interpreter_FOUND)
	add_test(NAME tst_native_live COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_native_live.py)
	set_tests_properties(tst_native_live PROPERTIES TIMEOUT 90)
set_tests_properties(tst_profiler tst_native_live PROPERTIES RUN_SERIAL TRUE)
endif()

ryte_add_test(tst_menugrouping SOURCES ${RYTE_SRC}/ui/MenuGrouping.cpp LIBS Qt6::Widgets)
