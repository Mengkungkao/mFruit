# mfruitos-store: mfruit-store, the mFruit OS Store. A C++ program; its views
# are the QML module MFruit.Store, which the build links into it. It reads
# the catalogue with libappstream and installs through PackageKit. Needs Qt
# 6.8, as Debian Trixie ships it, and the MFruit QML module (mfruitos-theme)
# at run time.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-store VERSION 0.1 LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
find_package(PkgConfig REQUIRED)
# The catalogue of Debian's archives.
pkg_check_modules(APPSTREAM REQUIRED IMPORTED_TARGET appstream>=1.0)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# The build tree holds the module's qmldir and types, for qmllint and the
# QML tests.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules the Store imports that are not Qt's:
# the directory that holds MFruit/ (desktop/themes in this repository). With
# it set, `ctest` lints every QML file, fails on any warning, and runs the
# QML tests.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint and tests")
# What the Store shares with Settings and the shell: desktop/common, and
# common/ beside the source in the package.
set(MFRUITOS_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../desktop/common" CACHE PATH "desktop/common")
set(common_dir "${MFRUITOS_COMMON_DIR}")

set(store_sources
    src/logging.h src/logging.cpp
    src/appcatalogue.h src/appcatalogue.cpp
    src/applist.h src/applist.cpp
    src/installedpackages.h src/installedpackages.cpp
    src/storelogic.h src/storelogic.cpp
    src/softwarepackage.h src/softwarepackage.cpp
    "${common_dir}/searchtext.h" "${common_dir}/searchtext.cpp"
    "${common_dir}/icontile.h" "${common_dir}/icontile.cpp"
    "${common_dir}/iconprovider.h" "${common_dir}/iconprovider.cpp"
    "${common_dir}/onewindow.h" "${common_dir}/onewindow.cpp"
    "${common_dir}/packagelogic.h" "${common_dir}/packagelogic.cpp"
    "${common_dir}/packagekit.h" "${common_dir}/packagekit.cpp"
)

# The module, as a static library that the program and the tests link.
qt_add_library(mfruitstore STATIC)
qt_add_qml_module(mfruitstore
    URI MFruit.Store
    VERSION 1.0
    SOURCES ${store_sources}
    # AppList is a QAbstractListModel, which QtQml.Models describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
target_include_directories(mfruitstore PUBLIC src "${common_dir}")
target_compile_options(mfruitstore PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitstore PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(mfruitstore PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick
    PRIVATE PkgConfig::APPSTREAM)

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    # A catalogue, an installed system, buses and a stand-in for PackageKit of
    # the tests' own.
    add_library(storetests STATIC
        tests/testcatalogue.h tests/testcatalogue.cpp
        tests/testbus.h tests/testbus.cpp
        tests/mockpackages.h tests/mockpackages.cpp
        "${common_dir}/tests/mocktransactions.h" "${common_dir}/tests/mocktransactions.cpp")
    target_include_directories(storetests PUBLIC tests "${common_dir}/tests")
    target_compile_options(storetests PRIVATE -Wall -Wextra)
    target_compile_definitions(storetests PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(storetests PUBLIC mfruitstore Qt6::DBus Qt6::Gui)

    # Reading the catalogue, and what dpkg says is installed.
    qt_add_executable(tst_catalogue tests/tst_catalogue.cpp)
    target_link_libraries(tst_catalogue PRIVATE storetests Qt6::Test)
    add_test(NAME catalogue COMMAND tst_catalogue)
    # The list and its search.
    qt_add_executable(tst_applist tests/tst_applist.cpp)
    target_link_libraries(tst_applist PRIVATE storetests Qt6::Test)
    add_test(NAME applist COMMAND tst_applist)
    set_tests_properties(applist PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # Installing, updating and removing a package; skipped without dbus-daemon.
    qt_add_executable(tst_softwarepackage tests/tst_softwarepackage.cpp)
    target_link_libraries(tst_softwarepackage PRIVATE storetests Qt6::Test)
    add_test(NAME softwarepackage COMMAND tst_softwarepackage)
endif()
