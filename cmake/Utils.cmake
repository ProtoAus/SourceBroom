macro(FIX_WIN32_PATH VARNAME)
    if(WIN32)
        STRING(REPLACE "/" "\\" ${VARNAME} "${${VARNAME}}")
    endif()
endmacro(FIX_WIN32_PATH)

macro(ADD_TARGET_PROPERTY TARGET PROPERTY VALUE)
    get_target_property(CURRENT_VALUE ${TARGET} ${PROPERTY})
    if(NOT CURRENT_VALUE)
        set_property(TARGET ${TARGET} PROPERTY ${PROPERTY} ${VALUE})
    else()
        LIST(APPEND CURRENT_VALUE ${VALUE})
        set_property(TARGET ${TARGET} PROPERTY ${PROPERTY} ${CURRENT_VALUE})
    endif()
endmacro(ADD_TARGET_PROPERTY)

# SourceBroom releases use semantic version tags ("v0.1.0", "v0.2.0-RC1"), separate from
# upstream TrenchBroom's "v2026.1"-style tags that are also present in this repository.
macro(GET_APP_VERSION_STR VERSION_MAJOR VERSION_MINOR VERSION_PATCH VERSION_RC VERSION_STR)
  if(NOT "${${VERSION_RC}}" STREQUAL "")
    set(${VERSION_STR} "${${VERSION_MAJOR}}.${${VERSION_MINOR}}.${${VERSION_PATCH}}-RC${${VERSION_RC}}")
  else()
    set(${VERSION_STR} "${${VERSION_MAJOR}}.${${VERSION_MINOR}}.${${VERSION_PATCH}}")
  endif()
endmacro(GET_APP_VERSION_STR)

macro(GET_APP_VERSION GIT_DESCRIBE VERSION_MAJOR VERSION_MINOR VERSION_PATCH VERSION_RC)
    STRING(REGEX MATCH "^v([0-9]+)[.]([0-9]+)[.]([0-9]+)(-RC([0-9]+))?" GIT_DESCRIBE_MATCH "${${GIT_DESCRIBE}}")

    if(GIT_DESCRIBE_MATCH)
        set(${VERSION_MAJOR} ${CMAKE_MATCH_1})
        set(${VERSION_MINOR} ${CMAKE_MATCH_2})
        set(${VERSION_PATCH} ${CMAKE_MATCH_3})
        set(${VERSION_RC} "${CMAKE_MATCH_5}")
    else()
        # GIT_DESCRIBE is not a SourceBroom release tag following the "v0.0.0" format.
        set(${VERSION_MAJOR} "0")
        set(${VERSION_MINOR} "0")
        set(${VERSION_PATCH} "0")
        set(${VERSION_RC} "")
    endif()
endmacro(GET_APP_VERSION)

macro(GET_GIT_DESCRIBE GIT SOURCE_DIR GIT_DESCRIBE)
    # When building tags, GitHub Actions checks them out as lightweight tags even if the original tag was annotated.
    # Pass --tags to enable git describe to match non-annotated tags.
    # Only SourceBroom's semantic release tags count; upstream TrenchBroom's "v2026.1" tags
    # must never become a SourceBroom version, even after merging upstream history.
    # Upstream's pre-2019 "v0.0.0-test", "v2.0.x" and "v2.1.x" tags also look semantic;
    # SourceBroom cannot reuse those tag names, so they are excluded too.
    execute_process(COMMAND ${GIT} describe --dirty --tags --match "v[0-9]*.[0-9]*.[0-9]*" --exclude "v0.0.0-*" --exclude "v2.0.*" --exclude "v2.1.*" WORKING_DIRECTORY ${SOURCE_DIR} OUTPUT_VARIABLE ${GIT_DESCRIBE} OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(${GIT_DESCRIBE})
        message(STATUS "Using version description \"${${GIT_DESCRIBE}}\" from git describe")
    endif()

    # On GitHub Actions, "git describe" will fail due to it being a shallow clone (for PR and branch builds),
    # and it is also useful to record in the version description whether it's a branch or PR build.
    # In this case, use:
    #  - TB_PULL_REQUEST_HEAD_SHA (ci.yml sets to the last commit on the PR branch before the merge commit)
    #  - or GITHUB_SHA (set by GitHub Actions)
    # and GITHUB_REF to construct a descriptive version string.
    # See: https://docs.github.com/en/actions/reference/environment-variables#default-environment-variables
    if(NOT ${GIT_DESCRIBE})
        if((NOT ("$ENV{GITHUB_SHA}" STREQUAL "")) AND (NOT ("$ENV{TB_PULL_REQUEST_HEAD_SHA}" STREQUAL "")))
            set(${GIT_DESCRIBE} "unstable-$ENV{GITHUB_REF}-$ENV{TB_PULL_REQUEST_HEAD_SHA}")
            # Replace / with _ because we need GIT_DESCRIBE to be valid to put in a filename for the final package
            string(REPLACE "/" "_" ${GIT_DESCRIBE} ${${GIT_DESCRIBE}})
            message(STATUS "Using version description \"${${GIT_DESCRIBE}}\" from environment variables TB_PULL_REQUEST_HEAD_SHA and GITHUB_REF")
        endif()
    endif()

    if(NOT ${GIT_DESCRIBE})
        if((NOT ("$ENV{GITHUB_SHA}" STREQUAL "")) AND (NOT ("$ENV{GITHUB_REF}" STREQUAL "")))
            set(${GIT_DESCRIBE} "unstable-$ENV{GITHUB_REF}-$ENV{GITHUB_SHA}")
            string(REPLACE "/" "_" ${GIT_DESCRIBE} ${${GIT_DESCRIBE}})
            message(STATUS "Using version description \"${${GIT_DESCRIBE}}\" from environment variables GITHUB_SHA and GITHUB_REF")
        endif()
    endif()

    if(NOT ${GIT_DESCRIBE})
        set(${GIT_DESCRIBE} "unknown")
        message(WARNING "Unable to determine version description; using \"${${GIT_DESCRIBE}}\"")
    endif()
endmacro(GET_GIT_DESCRIBE)

macro(GET_BUILD_PLATFORM PLATFORM_NAME)
    if(WIN32)
        set(${PLATFORM_NAME} "Win64")
    elseif(APPLE)
        set(${PLATFORM_NAME} "macOS")
    elseif(UNIX)
        set(${PLATFORM_NAME} "Linux")
    else()
        set(${PLATFORM_NAME} "Unknown")
    endif()
endmacro(GET_BUILD_PLATFORM)

# Generates a Windows manifest (from cmake/Utf8CodePage.manifest.in) that sets the
# process active code page to UTF-8, with its assemblyIdentity named after TARGET.
# Sets OUT_MANIFEST_PATH to the generated file's path. No-op (OUT_MANIFEST_PATH unset)
# if not building for Windows.
function(CONFIGURE_UTF8_MANIFEST TARGET OUT_MANIFEST_PATH)
    if(NOT WIN32)
        return()
    endif()

    set(TB_UTF8_MANIFEST_TARGET ${TARGET})
    set(manifest_out "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}_Utf8CodePage.manifest")
    configure_file("${TB_UTF8_MANIFEST_TEMPLATE}" "${manifest_out}" @ONLY)
    set(${OUT_MANIFEST_PATH} "${manifest_out}" PARENT_SCOPE)
endfunction(CONFIGURE_UTF8_MANIFEST)

# Embeds a Windows manifest into TARGET that sets the process active code page to
# UTF-8, so std::filesystem::path narrow conversions and other "A"-suffixed Win32/CRT
# file APIs handle non-ASCII paths losslessly instead of throwing or mangling them.
# No-op on non-Windows platforms. TARGET must not already embed its own manifest.
function(EMBED_UTF8_MANIFEST TARGET)
    if(NOT WIN32)
        return()
    endif()

    CONFIGURE_UTF8_MANIFEST(${TARGET} TB_UTF8_MANIFEST_PATH)

    set(rc_out "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}_Utf8CodePage.rc")
    configure_file("${TB_UTF8_RC_TEMPLATE}" "${rc_out}" @ONLY)
    target_sources(${TARGET} PRIVATE "${rc_out}")

    if(COMPILER_IS_MSVC)
        # Prevent the linker from also generating its own default manifest, which
        # would conflict with the RT_MANIFEST resource embedded above.
        target_link_options(${TARGET} PRIVATE "/MANIFEST:NO")
    endif()
endfunction(EMBED_UTF8_MANIFEST)
