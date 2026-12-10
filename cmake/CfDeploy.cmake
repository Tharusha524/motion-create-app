# Helpers that copy the Qt runtime next to an executable so it can run
# straight from the build folder (and so test discovery works).

get_target_property(_cf_qmake_location Qt6::qmake IMPORTED_LOCATION)
get_filename_component(CF_QT_BIN_DIR "${_cf_qmake_location}" DIRECTORY)
find_program(CF_WINDEPLOYQT windeployqt HINTS "${CF_QT_BIN_DIR}" NO_DEFAULT_PATH)

# cf_deploy_qt(<target>)
# Runs windeployqt after each build of <target>.
# Note: windeployqt 6.8.3 ignores --exclude-plugins for sqldrivers, so the
# unused ODBC/PostgreSQL/Mimer drivers are copied too (harmless: the app only
# loads qsqlite). Trimming is done by the installer (KNOWN_ISSUES KI-008).
function(cf_deploy_qt target)
    if(NOT WIN32)
        return()
    endif()
    if(NOT CF_WINDEPLOYQT)
        message(WARNING "windeployqt not found; ${target} may not run from the build folder.")
        return()
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CF_WINDEPLOYQT}"
                $<IF:$<CONFIG:Debug>,--debug,--release>
                --no-translations
                --no-compiler-runtime
                --no-opengl-sw
                --no-system-d3d-compiler
                --verbose 0
                "$<TARGET_FILE:${target}>"
        COMMENT "Deploying Qt runtime for ${target}"
        VERBATIM)
endfunction()
