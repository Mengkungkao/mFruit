# mfruitos-store: mfruit-store, mFruit Store. A C++ program; its views
# are the QML module MFruit.Store, which the build links into it. It reads
# the catalogue with libappstream and installs through PackageKit. Needs Qt
# 6.8, as Debian Trixie ships it, and the MFruit QML module (mfruitos-theme)
# at run time.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-store VERSION 0.15 LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Network Qml Quick WaylandClient)
find_package(PkgConfig REQUIRED)
# The catalogue of Debian's archives.
pkg_check_modules(APPSTREAM REQUIRED IMPORTED_TARGET appstream>=1.0)
# GSettings, for how the desktop looks.
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# The build tree holds the module's qmldir and types, for qmllint and the
# QML tests.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules mFruit Store imports that are not Qt's:
# the directory that holds MFruit/ (desktop/themes in this repository). With
# it set, `ctest` lints every QML file, fails on any warning, and runs the
# QML tests.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint and tests")
# What mFruit Store shares with Settings and the shell: desktop/common, and
# common/ beside the source in the package.
set(MFRUITOS_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../desktop/common" CACHE PATH "desktop/common")
set(common_dir "${MFRUITOS_COMMON_DIR}")

set(store_sources
    src/logging.h src/logging.cpp
    src/appcatalogue.h src/appcatalogue.cpp
    src/applist.h src/applist.cpp
    src/discover.h src/discover.cpp
    src/fileicons.h src/fileicons.cpp
    src/installedpackages.h src/installedpackages.cpp
    src/storelogic.h src/storelogic.cpp
    src/software.h
    src/softwarepackage.h src/softwarepackage.cpp
    src/mfruitapps.h src/mfruitapps.cpp
    src/mfruitappsoftware.h src/mfruitappsoftware.cpp
    src/piapps.h src/piapps.cpp
    src/piappssoftware.h src/piappssoftware.cpp
    src/pictures.h src/pictures.cpp
    src/store.h src/store.cpp
    src/wheel.h src/wheel.cpp
    "${common_dir}/builtinscreen.h"
    "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
    "${common_dir}/accesschoices.h" "${common_dir}/accesschoices.cpp"
    "${common_dir}/desktoplook.h" "${common_dir}/desktoplook.cpp"
    "${common_dir}/searchtext.h" "${common_dir}/searchtext.cpp"
    "${common_dir}/icontile.h" "${common_dir}/icontile.cpp"
    "${common_dir}/iconprovider.h" "${common_dir}/iconprovider.cpp"
    "${common_dir}/onewindow.h" "${common_dir}/onewindow.cpp"
    "${common_dir}/packagelogic.h" "${common_dir}/packagelogic.cpp"
    "${common_dir}/packagekit.h" "${common_dir}/packagekit.cpp"
    "${common_dir}/polkitask.h" "${common_dir}/polkitask.cpp"
    "${common_dir}/updatelogic.h" "${common_dir}/updatelogic.cpp"
    "${common_dir}/softwareupdates.h" "${common_dir}/softwareupdates.cpp"
)
set(store_qml
    qml/Main.qml
    qml/StoreView.qml
    qml/ListPage.qml
    qml/CategoriesPage.qml
    qml/DiscoverPage.qml
    qml/DiscoverCard.qml
    qml/DiscoverSection.qml
    qml/NavButton.qml
    qml/Navigation.qml
    qml/UpdatesHeader.qml
    qml/UpdatesFooter.qml
    qml/AppPage.qml
    qml/Facts.qml
    qml/Screenshots.qml
    qml/AppCell.qml
    qml/AppRow.qml
    qml/RowButton.qml
    qml/PillButton.qml
    "${common_dir}/qml/BackSwipe.qml"
    "${common_dir}/qml/InfoRow.qml"
    "${common_dir}/qml/NavigationBar.qml"
    "${common_dir}/qml/ProgressRow.qml"
    "${common_dir}/qml/StackPage.qml"
)
# The QML files sit at the module's top, not in qml/.
foreach(file ${store_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
# qmllint 6.8.2 crashes on any .js file with --max-warnings, as the test has it.
set_source_files_properties("${common_dir}/qml/typing.js" PROPERTIES
    QT_RESOURCE_ALIAS typing.js QT_QML_SKIP_QMLLINT TRUE)
# typingrule.h: the on-screen keyboard only for a text field. The shell has
# its test.
include("${common_dir}/typingrule.cmake")

# The module, as a static library that the program and the tests link.
qt_add_library(mfruitstore STATIC)
qt_add_qml_module(mfruitstore
    URI MFruit.Store
    VERSION 1.0
    SOURCES ${store_sources}
    QML_FILES ${store_qml} "${common_dir}/qml/typing.js"
    # For the title of its first page.
    RESOURCES org.mfruitos.Store.svg
    # AppList is a QAbstractListModel, which QtQml.Models describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
target_include_directories(mfruitstore PUBLIC src "${common_dir}")
target_compile_options(mfruitstore PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitstore PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    # What the shared sources log to.
    MFRUIT_LOG_CATEGORY="mfruit.store"
    # Where discover.json is.
    MFRUIT_STORE_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/mfruit-store")
target_link_libraries(mfruitstore PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick
    PRIVATE PkgConfig::APPSTREAM PkgConfig::GIO)
typing_rule(mfruitstore)

qt_add_executable(mfruit-store src/main.cpp)
target_compile_options(mfruit-store PRIVATE -Wall -Wextra)
target_compile_definitions(mfruit-store PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    MFRUITOS_STORE_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruit-store PRIVATE mfruitstore mfruitstoreplugin Qt6::Gui Qt6::Qml)

# The plugin for Pi-Apps, a package of its own (mfruitos-store-pi-apps): its
# script, and the window that asks for the password for sudo.
set(plugin_dir "${CMAKE_INSTALL_LIBEXECDIR}/mfruitos-store-pi-apps")
foreach(file PasswordView.qml PasswordPanel.qml PasswordOverlay.qml PasswordPlain.qml)
    set_source_files_properties("pi-apps/${file}" PROPERTIES QT_RESOURCE_ALIAS "${file}")
endforeach()
# It is linted by itself, below: qmllint knows no types of its layer-shell
# module.
set_source_files_properties(pi-apps/PasswordOverlay.qml PROPERTIES QT_QML_SKIP_QMLLINT TRUE QT_QML_SKIP_CACHEGEN TRUE)
qt_add_library(mfruitstorepassword STATIC)
qt_add_qml_module(mfruitstorepassword
    URI MFruit.StorePassword
    VERSION 1.0
    SOURCES
        pi-apps/passwordwindow.h pi-apps/passwordwindow.cpp
        "${common_dir}/personname.h" "${common_dir}/personname.cpp"
    # PasswordPanel.qml is a link to the shell's: one box for both.
    QML_FILES pi-apps/PasswordView.qml pi-apps/PasswordPanel.qml pi-apps/PasswordOverlay.qml pi-apps/PasswordPlain.qml
    DEPENDENCIES QtQuick
    IMPORT_PATH ${MFRUITOS_QML_IMPORT_PATH}
)
target_include_directories(mfruitstorepassword PUBLIC pi-apps)
target_compile_options(mfruitstorepassword PRIVATE -Wall -Wextra)
target_link_libraries(mfruitstorepassword PUBLIC mfruitstore Qt6::Gui Qt6::Qml Qt6::Quick)
qt_add_executable(mfruit-store-password pi-apps/main.cpp)
target_compile_options(mfruit-store-password PRIVATE -Wall -Wextra)
target_link_libraries(mfruit-store-password PRIVATE mfruitstorepassword mfruitstorepasswordplugin)
install(TARGETS mfruit-store-password RUNTIME DESTINATION "${plugin_dir}")
install(PROGRAMS pi-apps/pi-apps pi-apps/ask DESTINATION "${plugin_dir}")
install(PROGRAMS pi-apps/bin/sudo DESTINATION "${plugin_dir}/bin")
install(FILES pi-apps/hidden DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruitos-store-pi-apps")

install(TARGETS mfruit-store RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES org.mfruitos.Store.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES org.mfruitos.Store.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
install(FILES discover.json DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruit-store")
install(FILES mfruit-store.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")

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
        tests/testmfruitapps.h tests/testmfruitapps.cpp
        tests/testpiapps.h tests/testpiapps.cpp
        tests/testpictures.h tests/testpictures.cpp
        "${common_dir}/tests/mockpolkit.h"
        "${common_dir}/tests/mocktransactions.h" "${common_dir}/tests/mocktransactions.cpp")
    target_include_directories(storetests PUBLIC tests "${common_dir}/tests")
    target_compile_options(storetests PRIVATE -Wall -Wextra)
    target_compile_definitions(storetests PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(storetests PUBLIC mfruitstore Qt6::DBus Qt6::Gui PRIVATE PkgConfig::GIO)

    # Reading the catalogue, and what dpkg says is installed.
    qt_add_executable(tst_catalogue tests/tst_catalogue.cpp)
    target_link_libraries(tst_catalogue PRIVATE storetests Qt6::Test)
    add_test(NAME catalogue COMMAND tst_catalogue)
    # The list and its search.
    qt_add_executable(tst_applist tests/tst_applist.cpp)
    target_link_libraries(tst_applist PRIVATE storetests Qt6::Test)
    add_test(NAME applist COMMAND tst_applist)
    set_tests_properties(applist PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # What Discover shows of it.
    qt_add_executable(tst_discover tests/tst_discover.cpp)
    target_compile_definitions(tst_discover PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(tst_discover PRIVATE storetests Qt6::Test)
    add_test(NAME discover COMMAND tst_discover)
    # The icons for the lists.
    qt_add_executable(tst_icons tests/tst_icons.cpp)
    target_link_libraries(tst_icons PRIVATE storetests Qt6::Test)
    add_test(NAME icons COMMAND tst_icons)
    set_tests_properties(icons PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # An app's pictures, with a small web server of its own.
    qt_add_executable(tst_pictures tests/tst_pictures.cpp)
    target_link_libraries(tst_pictures PRIVATE storetests Qt6::Network Qt6::Test)
    add_test(NAME pictures COMMAND tst_pictures)
    # Installing, updating and removing a package; skipped without dbus-daemon.
    qt_add_executable(tst_softwarepackage tests/tst_softwarepackage.cpp)
    target_link_libraries(tst_softwarepackage PRIVATE storetests Qt6::Test)
    add_test(NAME softwarepackage COMMAND tst_softwarepackage)
    # The apps of Pi-Apps, with a stand-in for the plugin's script.
    qt_add_executable(tst_piapps tests/tst_piapps.cpp)
    target_link_libraries(tst_piapps PRIVATE storetests Qt6::Test)
    add_test(NAME piapps COMMAND tst_piapps)
    set_tests_properties(piapps PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # The apps in mFruit OS's own format, with a stand-in for mfruit-app.
    qt_add_executable(tst_mfruitapps tests/tst_mfruitapps.cpp)
    target_link_libraries(tst_mfruitapps PRIVATE storetests Qt6::Test)
    add_test(NAME mfruitapps COMMAND tst_mfruitapps)
    set_tests_properties(mfruitapps PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # It says its version without a screen.
    add_test(NAME version COMMAND mfruit-store --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "mfruit-store ${PROJECT_VERSION}")
endif()

# Every QML file of the module: the file lists what qt_add_qml_module knows of
# its imports, and any warning fails.
if(BUILD_TESTING AND MFRUITOS_QML_IMPORT_PATH)
    add_test(NAME qmllint
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitstore.rsp")

    add_test(NAME qmllint-password
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitstorepassword.rsp")
    add_test(NAME qmllint-password-overlay
        COMMAND Qt6::qmllint --max-warnings 0 --import disable --unresolved-type disable --missing-property disable
                --unqualified disable -I "${QT_QML_OUTPUT_DIRECTORY}" -I "${MFRUITOS_QML_IMPORT_PATH}"
                "${CMAKE_CURRENT_SOURCE_DIR}/pi-apps/PasswordOverlay.qml")
    # The password window, off screen.
    qt_add_executable(tst_password tests/tst_password.cpp)
    target_link_libraries(tst_password PRIVATE storetests mfruitstorepassword mfruitstorepasswordplugin Qt6::Test)
    add_test(NAME password COMMAND tst_password)
    set_tests_properties(password PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")

    # GNOME's settings as the tests have them, compiled.
    pkg_get_variable(COMPILE_SCHEMAS gio-2.0 glib_compile_schemas)
    set(test_schemas "${CMAKE_BINARY_DIR}/schemas")
    add_custom_command(OUTPUT "${test_schemas}/gschemas.compiled"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${test_schemas}"
        COMMAND "${COMPILE_SCHEMAS}" --strict "--targetdir=${test_schemas}" "${common_dir}/tests/schemas"
        DEPENDS "${common_dir}/tests/schemas/org.mfruitos.test.gschema.xml"
        VERBATIM)
    add_custom_target(test-schemas DEPENDS "${test_schemas}/gschemas.compiled")

    # The window driven with the keyboard and the mouse, off screen (Qt Quick
    # Test): tests/qml/tst_*.qml.
    find_package(Qt6 6.8 REQUIRED COMPONENTS QuickTest)
    qt_add_executable(tst_qml tests/tst_qml.cpp tests/mockcore.h tests/mocksystem.h)
    add_dependencies(tst_qml test-schemas)
    target_link_libraries(tst_qml PRIVATE storetests mfruitstore mfruitstoreplugin Qt6::DBus Qt6::Qml Qt6::QuickTest)
    target_compile_definitions(tst_qml PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml" TEST_SCHEMAS="${test_schemas}")
    add_test(NAME qml COMMAND tst_qml)
    set_tests_properties(qml PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")

    # The program: mfruit-store's main() with the tests' catalogue, started and
    # closed by tst_program; skipped without dbus-daemon.
    qt_add_executable(teststore src/main.cpp tests/testprogram.cpp)
    target_compile_definitions(teststore PRIVATE MFRUITOS_STORE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(teststore PRIVATE storetests mfruitstore mfruitstoreplugin Qt6::Gui Qt6::Qml)
    qt_add_executable(tst_program tests/tst_program.cpp)
    add_dependencies(tst_program teststore)
    target_compile_definitions(tst_program PRIVATE STORE_PROGRAM="$<TARGET_FILE:teststore>")
    target_link_libraries(tst_program PRIVATE storetests Qt6::DBus Qt6::Test)
    add_test(NAME program COMMAND tst_program)
    set_tests_properties(program PROPERTIES ENVIRONMENT "QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")
endif()
