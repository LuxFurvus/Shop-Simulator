cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use an out-of-source build: cmake -S . -B build/debug -G Ninja")
endif()

if(NOT CMAKE_HOST_WIN32)
    message(FATAL_ERROR "ShopSimulator requires a Windows host with MSVC and Windows SDK. See GENPLAN.md.")
endif()

# Set before project() so compiler checks and all subsequent targets use the same CRT.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ShopSimulator VERSION 0.1.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT CMAKE_C_COMPILER_ID STREQUAL "MSVC" OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    message(FATAL_ERROR "Select Microsoft Visual C++ for both C and C++. Install Desktop development with C++ and Windows SDK in Visual Studio Installer. See GENPLAN.md.")
endif()

string(TOLOWER "${CMAKE_C_COMPILER_ARCHITECTURE_ID}" SHOP_SIMULATOR_C_ARCHITECTURE)
string(TOLOWER "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}" SHOP_SIMULATOR_CXX_ARCHITECTURE)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT SHOP_SIMULATOR_C_ARCHITECTURE STREQUAL "x64" OR NOT SHOP_SIMULATOR_CXX_ARCHITECTURE STREQUAL "x64")
    message(FATAL_ERROR "Only Windows x64 is supported. Select an x64 MSVC toolchain in Rider or open Developer PowerShell with the x64 target architecture. See GENPLAN.md.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Validate SDK import libraries without adding our own compile/run probes.
foreach(SHOP_SIMULATOR_SDK_LIBRARY IN ITEMS ws2_32 crypt32 shell32 user32 bcrypt)
    find_library(SHOP_SIMULATOR_${SHOP_SIMULATOR_SDK_LIBRARY}_LIBRARY
        NAMES "${SHOP_SIMULATOR_SDK_LIBRARY}"
        HINTS ${CMAKE_C_IMPLICIT_LINK_DIRECTORIES} ${CMAKE_CXX_IMPLICIT_LINK_DIRECTORIES} ENV LIB
    )
    if(NOT SHOP_SIMULATOR_${SHOP_SIMULATOR_SDK_LIBRARY}_LIBRARY)
        message(FATAL_ERROR "Windows SDK library ${SHOP_SIMULATOR_SDK_LIBRARY}.lib is missing. Install Windows 10/11 SDK and select an x64 MSVC environment. See GENPLAN.md.")
    endif()
endforeach()

find_package(Threads REQUIRED)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Dependencies.cmake")

# Define only the targets we use; upstream projects, examples, tests and installs
# are deliberately not added. Header-only httplib enables no TLS/compression macros.
add_library(shop_httplib INTERFACE)
add_library(httplib::httplib ALIAS shop_httplib)
target_include_directories(shop_httplib SYSTEM INTERFACE "${SHOP_SIMULATOR_HTTPLIB_SOURCE_DIR}")
target_compile_definitions(shop_httplib INTERFACE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(shop_httplib INTERFACE
    Threads::Threads
    "${SHOP_SIMULATOR_ws2_32_LIBRARY}"
    "${SHOP_SIMULATOR_crypt32_LIBRARY}"
)

add_library(shop_json INTERFACE)
add_library(nlohmann_json::nlohmann_json ALIAS shop_json)
target_include_directories(shop_json SYSTEM INTERFACE "${SHOP_SIMULATOR_JSON_SOURCE_DIR}/single_include")

add_library(shop_sqlite STATIC "${SHOP_SIMULATOR_SQLITE_SOURCE_DIR}/sqlite3.c")
add_library(SQLite::SQLite3 ALIAS shop_sqlite)
target_include_directories(shop_sqlite SYSTEM PUBLIC "${SHOP_SIMULATOR_SQLITE_SOURCE_DIR}")
target_compile_definitions(shop_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION=1)
target_link_libraries(shop_sqlite PRIVATE Threads::Threads)

add_library(Contracts INTERFACE)
target_include_directories(Contracts INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src/contracts/include")

add_library(Catalog STATIC src/catalog/Catalog.cpp)
target_include_directories(Catalog PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/catalog/include")
target_link_libraries(Catalog PUBLIC Contracts)

add_library(TradeRules STATIC src/trade_rules/TradeRules.cpp src/trade_rules/TransferRules.cpp)
target_include_directories(TradeRules PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/trade_rules/include")
target_link_libraries(TradeRules PUBLIC Contracts)

add_library(Development STATIC src/development/Development.cpp)
target_include_directories(Development PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/development/include")
target_link_libraries(Development PUBLIC Contracts PRIVATE Catalog TradeRules)

add_library(Ledger STATIC src/ledger/Ledger.cpp src/ledger/JournalReplay.cpp)
target_include_directories(Ledger PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/ledger/include")
target_link_libraries(Ledger PUBLIC Contracts PRIVATE Catalog Development)

add_library(Simulation STATIC src/simulation/Simulation.cpp)
target_include_directories(Simulation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/simulation/include")
target_link_libraries(Simulation PUBLIC Contracts)

add_library(Automation STATIC src/automation/Automation.cpp)
target_include_directories(Automation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/automation/include")
target_link_libraries(Automation PUBLIC Contracts)

add_library(Adaptation STATIC src/adaptation/Adaptation.cpp)
target_include_directories(Adaptation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/adaptation/include")
target_link_libraries(Adaptation PUBLIC Contracts)

add_library(Application STATIC src/application/Application.cpp
    src/application/SimulationApplication.cpp src/application/SimulationWorker.cpp src/application/DayProcessor.cpp)
add_library(Reporting STATIC src/reporting/Reporting.cpp)
target_include_directories(Reporting PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/reporting/include")
target_link_libraries(Reporting PUBLIC Contracts)
target_include_directories(Application PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/application/include")
target_link_libraries(Application PUBLIC Contracts PRIVATE Catalog TradeRules Ledger Reporting Simulation Automation Adaptation Development Threads::Threads)

add_library(StorageSqlite STATIC
    src/storage_sqlite/StorageSqlite.cpp
    src/storage_sqlite/StorageQueries.cpp
    src/storage_sqlite/OperationReader.cpp
    src/storage_sqlite/SqliteConnection.cpp
    src/storage_sqlite/Schema.cpp)
target_sources(StorageSqlite PRIVATE src/storage_sqlite/SimulationSchema.cpp src/storage_sqlite/SimulationStorage.cpp src/storage_sqlite/NetworkSchema.cpp src/storage_sqlite/NetworkStorage.cpp)
target_sources(StorageSqlite PRIVATE src/storage_sqlite/AdaptationSchema.cpp src/storage_sqlite/AdaptationStorage.cpp)
target_include_directories(StorageSqlite PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/storage_sqlite/include")
target_link_libraries(StorageSqlite PUBLIC Application PRIVATE SQLite::SQLite3)

add_library(JsonCodec STATIC src/json_codec/JsonCodec.cpp)
target_include_directories(JsonCodec PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/json_codec/include")
target_link_libraries(JsonCodec PUBLIC Contracts PRIVATE nlohmann_json::nlohmann_json)

# Reconfigure when an embedded asset changes; no external web toolchain is required.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/style.css"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/api.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/accounting.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/money.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/operation_view.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/simulation.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/network.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/adaptation.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/scene.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/web/ui.js")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html" SHOP_HTML)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/style.css" SHOP_CSS)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/api.js" SHOP_API)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/accounting.js" SHOP_ACCOUNTING)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/money.js" SHOP_MONEY)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/operation_view.js" SHOP_OPERATION_VIEW)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/simulation.js" SHOP_SIMULATION)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/network.js" SHOP_NETWORK)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/adaptation.js" SHOP_ADAPTATION)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/scene.js" SHOP_SCENE)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/ui.js" SHOP_UI)
configure_file(src/web_assets/WebAssets.cpp.in generated/WebAssets.cpp @ONLY)
add_library(WebAssets STATIC "${CMAKE_CURRENT_BINARY_DIR}/generated/WebAssets.cpp")
target_include_directories(WebAssets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/web_assets/include")

add_library(HttpServer STATIC src/http_server/HttpServer.cpp)
target_include_directories(HttpServer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/http_server/include")
target_link_libraries(HttpServer PRIVATE Application JsonCodec WebAssets httplib::httplib)

add_library(WindowsHost STATIC src/windows_host/WindowsHost.cpp)
target_include_directories(WindowsHost PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/windows_host/include")
target_link_libraries(WindowsHost PRIVATE Application Catalog Ledger StorageSqlite HttpServer Simulation
    "${SHOP_SIMULATOR_shell32_LIBRARY}" "${SHOP_SIMULATOR_user32_LIBRARY}" "${SHOP_SIMULATOR_bcrypt_LIBRARY}")
target_compile_definitions(WindowsHost PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(ShopSimulator WIN32 main.cpp)
target_link_libraries(ShopSimulator PRIVATE WindowsHost)
# Retain the project's sole global main() while launching without a console window.
target_link_options(ShopSimulator PRIVATE /ENTRY:mainCRTStartup)

# GoogleTest 1.17.0 is pinned to its release commit; only ShopTests uses it.
include(FetchContent)
set(BUILD_GMOCK OFF CACHE BOOL "Build GoogleMock" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "Install GoogleTest" FORCE)
set(gtest_build_tests OFF CACHE BOOL "Build GoogleTest's own tests" FORCE)
set(gtest_build_samples OFF CACHE BOOL "Build GoogleTest samples" FORCE)
set(gtest_force_shared_crt OFF CACHE BOOL "Use the shared MSVC runtime for GoogleTest" FORCE)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/52eb8108c5bdec04579160ae17225d66034bd723.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(googletest)
# The directory property also works with the project's minimum CMake 3.25.
set_property(DIRECTORY "${googletest_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL TRUE)

add_executable(ShopTests EXCLUDE_FROM_ALL
    tests/TradeRules.test.cpp
    tests/Ledger.test.cpp
    tests/Reporting.test.cpp
    tests/Automation.test.cpp
    tests/Simulation.test.cpp
    tests/Development.test.cpp
    tests/Adaptation.test.cpp)
target_link_libraries(ShopTests PRIVATE
    TradeRules Ledger Reporting Automation Simulation Development Adaptation GTest::gtest_main)

enable_testing()
include(GoogleTest)
gtest_discover_tests(ShopTests DISCOVERY_MODE PRE_TEST)

foreach(SHOP_TARGET IN ITEMS Catalog TradeRules Development Ledger Reporting Simulation Automation Adaptation Application StorageSqlite JsonCodec WebAssets HttpServer WindowsHost ShopSimulator ShopTests)
    target_compile_options(${SHOP_TARGET} PRIVATE /utf-8 /W4 /permissive-)
endforeach()

message(STATUS "ShopSimulator: Windows x64, C++20, static MSVC runtime (/MT; /MTd in Debug)")
message(STATUS "SDK: ws2_32=${SHOP_SIMULATOR_ws2_32_LIBRARY}")
message(STATUS "SDK: crypt32=${SHOP_SIMULATOR_crypt32_LIBRARY}")
message(STATUS "SDK: shell32=${SHOP_SIMULATOR_shell32_LIBRARY}")
