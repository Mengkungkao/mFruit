cmake_minimum_required(VERSION 3.25)
# The version is the package's (debian/changelog); tests/test_apps.py checks
# that they agree.
project(mfruitos-apps VERSION 0.4 LANGUAGES C)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0>=2.80 gio-unix-2.0)
pkg_check_modules(JSON REQUIRED IMPORTED_TARGET json-glib-1.0)
pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl>=7.85)
pkg_check_modules(ARCHIVE REQUIRED IMPORTED_TARGET libarchive)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

# platform/api/ beside this folder (api/ beside apps/ in the source package).
set(API_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../api" CACHE PATH "The folder of the manifest's schema")

# The template that "new" copies, and the sample: platform/sdk/.
set(SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sdk" CACHE PATH "The folder of the template and the sample")

function(add_program name)
    add_executable(${name} src/apps.c src/apps.h src/author.c src/author.h src/catalogue.c src/catalogue.h src/files.c src/files.h src/main.c src/manifest.c src/manifest.h)
    target_link_libraries(${name} PRIVATE PkgConfig::GIO PkgConfig::JSON PkgConfig::ARCHIVE PkgConfig::CURL)
    target_compile_definitions(${name} PRIVATE G_LOG_DOMAIN="mfruit-app" APPS_VERSION="${PROJECT_VERSION}"
        CATALOGUE_PAGES="https://github.com/Mengkungkao/mFruit"
        CATALOGUE_URL="https://mengkungkao.github.io/mFruit/catalogue/catalogue.json.asc"
        APP_SDK="${CMAKE_INSTALL_FULL_DATADIR}/mfruitos/sdk"
        MFRUIT_APP="${CMAKE_INSTALL_FULL_BINDIR}/mfruit-app"
        GLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_80 GLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_80)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wshadow -Wstrict-prototypes)
endfunction()

add_program(mfruit-app)
install(TARGETS mfruit-app RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${API_DIR}/manifest.schema.json DESTINATION ${CMAKE_INSTALL_DATADIR}/mfruitos/api)
install(DIRECTORY ${SDK_DIR}/template ${SDK_DIR}/hello-hardware DESTINATION ${CMAKE_INSTALL_DATADIR}/mfruitos/sdk
    USE_SOURCE_PERMISSIONS PATTERN __pycache__ EXCLUDE)

# The same program, which tests/test_apps.py can stop at any step, as a power
# cut would, and give another computer's files. It is not installed.
option(BUILD_TESTING "Build the program for the tests" ON)
if(BUILD_TESTING)
    add_program(mfruit-app-testing)
    target_compile_definitions(mfruit-app-testing PRIVATE APP_TESTING)
endif()
