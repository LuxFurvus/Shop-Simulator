cmake_minimum_required(VERSION 3.25)
include_guard(GLOBAL)

# This file is also a standalone downloader: cmake -P cmake/Dependencies.cmake.
# It must never enable a language, configure an upstream project or run a compiler.
get_filename_component(SHOP_SIMULATOR_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(REAL_PATH "${SHOP_SIMULATOR_ROOT}" SHOP_SIMULATOR_ROOT)
set(SHOP_SIMULATOR_EXTERNAL_DIR "${SHOP_SIMULATOR_ROOT}/external")
file(MAKE_DIRECTORY "${SHOP_SIMULATOR_EXTERNAL_DIR}")
file(REAL_PATH "${SHOP_SIMULATOR_EXTERNAL_DIR}" SHOP_SIMULATOR_EXTERNAL_REAL_DIR)
cmake_path(IS_PREFIX SHOP_SIMULATOR_ROOT "${SHOP_SIMULATOR_EXTERNAL_REAL_DIR}" NORMALIZE SHOP_SIMULATOR_EXTERNAL_IS_LOCAL)
if(NOT SHOP_SIMULATOR_EXTERNAL_IS_LOCAL OR SHOP_SIMULATOR_EXTERNAL_REAL_DIR STREQUAL SHOP_SIMULATOR_ROOT)
    message(FATAL_ERROR "The external directory must resolve inside the project: ${SHOP_SIMULATOR_EXTERNAL_DIR}")
endif()
file(MAKE_DIRECTORY "${SHOP_SIMULATOR_EXTERNAL_DIR}/downloads" "${SHOP_SIMULATOR_EXTERNAL_DIR}/.staging")

file(LOCK "${SHOP_SIMULATOR_EXTERNAL_DIR}/.dependencies.lock" GUARD PROCESS TIMEOUT 120 RESULT_VARIABLE SHOP_SIMULATOR_LOCK_RESULT)
if(NOT SHOP_SIMULATOR_LOCK_RESULT STREQUAL "0")
    message(FATAL_ERROR "Cannot lock dependency cache: ${SHOP_SIMULATOR_LOCK_RESULT}")
endif()

set(SHOP_SIMULATOR_DEPENDENCIES HTTPLIB JSON SQLITE)

set(SHOP_DEP_HTTPLIB_NAME "cpp-httplib")
set(SHOP_DEP_HTTPLIB_VERSION "0.71.0")
set(SHOP_DEP_HTTPLIB_DIRECTORY "cpp-httplib-0.71.0")
set(SHOP_DEP_HTTPLIB_ARCHIVE "cpp-httplib-0.71.0.zip")
set(SHOP_DEP_HTTPLIB_ARCHIVE_ROOT "cpp-httplib-0.71.0")
set(SHOP_DEP_HTTPLIB_URL "https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.71.0.zip")
# SHA256 of the official tagged source archive, downloaded over verified HTTPS.
set(SHOP_DEP_HTTPLIB_HASH_ALGORITHM SHA256)
set(SHOP_DEP_HTTPLIB_HASH "cd4d0b2d437d392cf7d0aa7959b07baf6668a5ec2911e18f321e8759dd376466")
set(SHOP_DEP_HTTPLIB_FILES
    "httplib.h|46b65a60191ad2ece1b3e15288ee95c10929d22b965a08f8e61dc44a45e2b9b9"
    "LICENSE|4b45cbe16d7b71b89ae6127e26e0d90a029198ca5e958ad8e3d0b8bbed364d8b"
)

set(SHOP_DEP_JSON_NAME "nlohmann/json")
set(SHOP_DEP_JSON_VERSION "3.12.0")
set(SHOP_DEP_JSON_DIRECTORY "json-3.12.0")
set(SHOP_DEP_JSON_ARCHIVE "json-3.12.0.tar.xz")
set(SHOP_DEP_JSON_ARCHIVE_ROOT "json")
set(SHOP_DEP_JSON_URL "https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz")
# Published at https://github.com/nlohmann/json/releases/tag/v3.12.0.
set(SHOP_DEP_JSON_HASH_ALGORITHM SHA256)
set(SHOP_DEP_JSON_HASH "42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa")
set(SHOP_DEP_JSON_FILES
    "single_include/nlohmann/json.hpp|aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63"
    "single_include/nlohmann/json_fwd.hpp|fb6aa70cbece087f37ab4685c182b287c53be54f785f981b9db9d30d2d028b37"
    "LICENSE.MIT|46a65cffd1ea955132d95a8dd921640714a8d6b537d2e4e482d31145ae95b603"
)

set(SHOP_DEP_SQLITE_NAME "SQLite amalgamation")
set(SHOP_DEP_SQLITE_VERSION "3.55.0")
set(SHOP_DEP_SQLITE_DIRECTORY "sqlite-3.55.0")
set(SHOP_DEP_SQLITE_ARCHIVE "sqlite-amalgamation-3550000.zip")
set(SHOP_DEP_SQLITE_ARCHIVE_ROOT "sqlite-amalgamation-3550000")
set(SHOP_DEP_SQLITE_URL "https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip")
# Official SHA3-256 from https://www.sqlite.org/download.html (3.55.0).
set(SHOP_DEP_SQLITE_HASH_ALGORITHM SHA3_256)
set(SHOP_DEP_SQLITE_HASH "d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214")
set(SHOP_DEP_SQLITE_FILES
    "sqlite3.c|d16663a4682aed21b2e595c68d94758b94c1efba655636093cf18f12b4c1df5a"
    "sqlite3.h|40f64c4288bb9ec835d5f8926bfcbb610e715af625d4041a4d82beaaa3945ed6"
    "sqlite3ext.h|48963abfefb41ac329ef9d706acb5eadba952a99a748285c9ded6b5e0942721b"
)

message(STATUS "Dependency cache: ${SHOP_SIMULATOR_EXTERNAL_DIR}")
foreach(SHOP_DEP_ID IN LISTS SHOP_SIMULATOR_DEPENDENCIES)
    set(SHOP_DEP_NAME "${SHOP_DEP_${SHOP_DEP_ID}_NAME}")
    set(SHOP_DEP_VERSION "${SHOP_DEP_${SHOP_DEP_ID}_VERSION}")
    set(SHOP_DEP_URL "${SHOP_DEP_${SHOP_DEP_ID}_URL}")
    set(SHOP_DEP_HASH_ALGORITHM "${SHOP_DEP_${SHOP_DEP_ID}_HASH_ALGORITHM}")
    set(SHOP_DEP_EXPECTED_HASH "${SHOP_DEP_${SHOP_DEP_ID}_HASH}")
    set(SHOP_DEP_ARCHIVE "${SHOP_SIMULATOR_EXTERNAL_DIR}/downloads/${SHOP_DEP_${SHOP_DEP_ID}_ARCHIVE}")
    set(SHOP_DEP_SOURCE_DIR "${SHOP_SIMULATOR_EXTERNAL_DIR}/${SHOP_DEP_${SHOP_DEP_ID}_DIRECTORY}")
    set(SHOP_DEP_STAGING_DIR "${SHOP_SIMULATOR_EXTERNAL_DIR}/.staging/${SHOP_DEP_ID}")
    set(SHOP_DEP_STAGED_SOURCE_DIR "${SHOP_DEP_STAGING_DIR}/${SHOP_DEP_${SHOP_DEP_ID}_ARCHIVE_ROOT}")

    # Check resolved absolute paths before any recursive replacement on Windows.
    foreach(SHOP_DEP_MANAGED_DIR IN ITEMS "${SHOP_DEP_SOURCE_DIR}" "${SHOP_DEP_STAGING_DIR}")
        if(EXISTS "${SHOP_DEP_MANAGED_DIR}" OR IS_SYMLINK "${SHOP_DEP_MANAGED_DIR}")
            file(REAL_PATH "${SHOP_DEP_MANAGED_DIR}" SHOP_DEP_RESOLVED_DIR)
        else()
            get_filename_component(SHOP_DEP_PARENT_DIR "${SHOP_DEP_MANAGED_DIR}" DIRECTORY)
            get_filename_component(SHOP_DEP_DIRECTORY_NAME "${SHOP_DEP_MANAGED_DIR}" NAME)
            file(REAL_PATH "${SHOP_DEP_PARENT_DIR}" SHOP_DEP_RESOLVED_PARENT_DIR)
            set(SHOP_DEP_RESOLVED_DIR "${SHOP_DEP_RESOLVED_PARENT_DIR}/${SHOP_DEP_DIRECTORY_NAME}")
        endif()
        cmake_path(IS_PREFIX SHOP_SIMULATOR_EXTERNAL_REAL_DIR "${SHOP_DEP_RESOLVED_DIR}" NORMALIZE SHOP_DEP_IS_LOCAL)
        if(NOT SHOP_DEP_IS_LOCAL OR SHOP_DEP_RESOLVED_DIR STREQUAL SHOP_SIMULATOR_EXTERNAL_REAL_DIR)
            message(FATAL_ERROR "${SHOP_DEP_NAME}: refusing to replace a directory outside external/: ${SHOP_DEP_RESOLVED_DIR}")
        endif()
    endforeach()

    set(SHOP_DEP_SOURCES_VALID TRUE)
    foreach(SHOP_DEP_FILE_RECORD IN LISTS SHOP_DEP_${SHOP_DEP_ID}_FILES)
        string(REPLACE "|" ";" SHOP_DEP_FILE_PARTS "${SHOP_DEP_FILE_RECORD}")
        list(GET SHOP_DEP_FILE_PARTS 0 SHOP_DEP_RELATIVE_FILE)
        list(GET SHOP_DEP_FILE_PARTS 1 SHOP_DEP_FILE_EXPECTED_HASH)
        set(SHOP_DEP_SOURCE_FILE "${SHOP_DEP_SOURCE_DIR}/${SHOP_DEP_RELATIVE_FILE}")
        if(NOT EXISTS "${SHOP_DEP_SOURCE_FILE}" OR IS_DIRECTORY "${SHOP_DEP_SOURCE_FILE}")
            set(SHOP_DEP_SOURCES_VALID FALSE)
            break()
        endif()
        file(SHA256 "${SHOP_DEP_SOURCE_FILE}" SHOP_DEP_FILE_HASH)
        if(NOT SHOP_DEP_FILE_HASH STREQUAL SHOP_DEP_FILE_EXPECTED_HASH)
            set(SHOP_DEP_SOURCES_VALID FALSE)
            break()
        endif()
    endforeach()

    set(SHOP_DEP_ARCHIVE_VALID FALSE)
    if(EXISTS "${SHOP_DEP_ARCHIVE}" AND NOT IS_DIRECTORY "${SHOP_DEP_ARCHIVE}")
        file(${SHOP_DEP_HASH_ALGORITHM} "${SHOP_DEP_ARCHIVE}" SHOP_DEP_ARCHIVE_HASH)
        if(SHOP_DEP_ARCHIVE_HASH STREQUAL SHOP_DEP_EXPECTED_HASH)
            set(SHOP_DEP_ARCHIVE_VALID TRUE)
            message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: archive ${SHOP_DEP_HASH_ALGORITHM} OK")
        else()
            message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: cached archive checksum mismatch; will not use it. URL: ${SHOP_DEP_URL}")
        endif()
    endif()

    if(SHOP_DEP_SOURCES_VALID)
        message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: cached source files SHA256 OK; no download")
    else()
        if(NOT SHOP_DEP_ARCHIVE_VALID)
            message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: downloading ${SHOP_DEP_URL}")
            set(SHOP_DEP_PART_FILE "${SHOP_DEP_ARCHIVE}.part")
            file(DOWNLOAD "${SHOP_DEP_URL}" "${SHOP_DEP_PART_FILE}"
                TLS_VERIFY ON
                TIMEOUT 180
                INACTIVITY_TIMEOUT 30
                STATUS SHOP_DEP_DOWNLOAD_STATUS
            )
            list(GET SHOP_DEP_DOWNLOAD_STATUS 0 SHOP_DEP_DOWNLOAD_CODE)
            list(GET SHOP_DEP_DOWNLOAD_STATUS 1 SHOP_DEP_DOWNLOAD_MESSAGE)
            if(NOT SHOP_DEP_DOWNLOAD_CODE EQUAL 0)
                file(REMOVE "${SHOP_DEP_PART_FILE}")
                message(FATAL_ERROR "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: download failed (${SHOP_DEP_DOWNLOAD_CODE}): ${SHOP_DEP_DOWNLOAD_MESSAGE}\nURL: ${SHOP_DEP_URL}\nCheck internet/proxy/certificates and rerun cmake -P cmake/Dependencies.cmake.")
            endif()
            file(${SHOP_DEP_HASH_ALGORITHM} "${SHOP_DEP_PART_FILE}" SHOP_DEP_DOWNLOAD_HASH)
            if(NOT SHOP_DEP_DOWNLOAD_HASH STREQUAL SHOP_DEP_EXPECTED_HASH)
                file(REMOVE "${SHOP_DEP_PART_FILE}")
                message(FATAL_ERROR "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: ${SHOP_DEP_HASH_ALGORITHM} mismatch.\nURL: ${SHOP_DEP_URL}\nExpected: ${SHOP_DEP_EXPECTED_HASH}\nReceived: ${SHOP_DEP_DOWNLOAD_HASH}")
            endif()
            file(RENAME "${SHOP_DEP_PART_FILE}" "${SHOP_DEP_ARCHIVE}" RESULT SHOP_DEP_RENAME_RESULT)
            if(NOT SHOP_DEP_RENAME_RESULT STREQUAL "0")
                message(FATAL_ERROR "${SHOP_DEP_NAME}: cannot save verified archive: ${SHOP_DEP_RENAME_RESULT}\nURL: ${SHOP_DEP_URL}")
            endif()
            message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: downloaded archive ${SHOP_DEP_HASH_ALGORITHM} OK")
        endif()

        # Extract into staging; replace the installed tree only after validation.
        file(REMOVE_RECURSE "${SHOP_DEP_STAGING_DIR}")
        file(MAKE_DIRECTORY "${SHOP_DEP_STAGING_DIR}")
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E tar xf "${SHOP_DEP_ARCHIVE}"
            WORKING_DIRECTORY "${SHOP_DEP_STAGING_DIR}"
            RESULT_VARIABLE SHOP_DEP_EXTRACT_RESULT
            ERROR_VARIABLE SHOP_DEP_EXTRACT_ERROR
        )
        if(NOT SHOP_DEP_EXTRACT_RESULT STREQUAL "0")
            message(FATAL_ERROR "${SHOP_DEP_NAME}: extraction failed: ${SHOP_DEP_EXTRACT_ERROR}\nURL: ${SHOP_DEP_URL}")
        endif()

        foreach(SHOP_DEP_FILE_RECORD IN LISTS SHOP_DEP_${SHOP_DEP_ID}_FILES)
            string(REPLACE "|" ";" SHOP_DEP_FILE_PARTS "${SHOP_DEP_FILE_RECORD}")
            list(GET SHOP_DEP_FILE_PARTS 0 SHOP_DEP_RELATIVE_FILE)
            list(GET SHOP_DEP_FILE_PARTS 1 SHOP_DEP_FILE_EXPECTED_HASH)
            set(SHOP_DEP_STAGED_FILE "${SHOP_DEP_STAGED_SOURCE_DIR}/${SHOP_DEP_RELATIVE_FILE}")
            if(NOT EXISTS "${SHOP_DEP_STAGED_FILE}" OR IS_DIRECTORY "${SHOP_DEP_STAGED_FILE}")
                message(FATAL_ERROR "${SHOP_DEP_NAME}: archive is missing ${SHOP_DEP_RELATIVE_FILE}\nURL: ${SHOP_DEP_URL}")
            endif()
            file(SHA256 "${SHOP_DEP_STAGED_FILE}" SHOP_DEP_FILE_HASH)
            if(NOT SHOP_DEP_FILE_HASH STREQUAL SHOP_DEP_FILE_EXPECTED_HASH)
                message(FATAL_ERROR "${SHOP_DEP_NAME}: extracted file checksum mismatch: ${SHOP_DEP_RELATIVE_FILE}\nURL: ${SHOP_DEP_URL}")
            endif()
        endforeach()

        file(REMOVE_RECURSE "${SHOP_DEP_SOURCE_DIR}")
        file(RENAME "${SHOP_DEP_STAGED_SOURCE_DIR}" "${SHOP_DEP_SOURCE_DIR}" RESULT SHOP_DEP_RENAME_RESULT)
        if(NOT SHOP_DEP_RENAME_RESULT STREQUAL "0")
            message(FATAL_ERROR "${SHOP_DEP_NAME}: cannot install verified sources: ${SHOP_DEP_RENAME_RESULT}\nURL: ${SHOP_DEP_URL}")
        endif()
        file(REMOVE_RECURSE "${SHOP_DEP_STAGING_DIR}")
        message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: installed source files SHA256 OK")
    endif()

    set(SHOP_SIMULATOR_${SHOP_DEP_ID}_SOURCE_DIR "${SHOP_DEP_SOURCE_DIR}")
    message(STATUS "${SHOP_DEP_NAME} ${SHOP_DEP_VERSION}: READY (${SHOP_DEP_SOURCE_DIR})")
endforeach()

file(LOCK "${SHOP_SIMULATOR_EXTERNAL_DIR}/.dependencies.lock" RELEASE)
message(STATUS "All 3 dependency source packages are ready. No compilation was performed by this downloader.")
