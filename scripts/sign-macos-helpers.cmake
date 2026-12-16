# Sign embedded executables before the outer development bundle. Packaging later
# applies the distribution identity to these files and the bundled frameworks.
if(NOT IS_DIRECTORY "${APP}/Contents/MacOS")
	message(FATAL_ERROR "Missing application bundle: ${APP}")
endif()
file(GLOB helpers "${APP}/Contents/MacOS/ryte-*" "${APP}/Contents/Helpers/ryte")
foreach(helper IN LISTS helpers)
	if(NOT IS_DIRECTORY "${helper}")
		execute_process(COMMAND codesign --force --sign - "${helper}"
			COMMAND_ERROR_IS_FATAL ANY)
	endif()
endforeach()
