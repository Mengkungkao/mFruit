# mfruitos-processing: mfruit-processing, Processing. A C++ program; its views
# are the QML module MFruit.Processing, which the build links into it. It reads
# /proc, and asks the compositor and the person's systemd to end an app. Needs
# Qt 6.8, as Debian Trixie ships it, and the MFruit QML module
# (mfruitos-theme) at run time.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-processing VERSION 0.11 LANGUAGES C CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick WaylandClient)
find_package(PkgConfig REQUIRED)
# GSettings, for how the desktop looks, and desktop files.
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0 gio-unix-2.0)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# The build tree holds the module's qmldir and types, for qmllint and the
# QML tests.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules Processing imports that are not Qt's: the
# directory that holds MFruit/ (desktop/themes in this repository). With it
# set, `ctest` lints every QML file, fails on any warning, and runs the QML
# tests.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint and tests")
# What Processing shares with Settings and mFruit Store: desktop/common, and
# common/ beside the source in the package.
set(MFRUITOS_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../desktop/common" CACHE PATH "desktop/common")
set(common_dir "${MFRUITOS_COMMON_DIR}")
# typingrule.h: the on-screen keyboard only for a text field. The shell has
# its test.
include("${common_dir}/typingrule.cmake")

set(processing_sources
    src/activity.h src/activity.cpp
    src/activitylist.h src/activitylist.cpp
    src/appwindows.h src/appwindows.cpp
    src/chosen.h src/chosen.cpp
    src/directory.h src/directory.cpp
    src/logging.h src/logging.cpp
    src/meter.h src/meter.cpp
    src/names.h src/names.cpp
    src/plainnames.h src/plainnames.cpp
    src/procreader.h src/procreader.cpp
    src/snapshot.h
    src/systemdunits.h
    src/tally.h src/tally.cpp
    src/units.h src/units.cpp
    src/waylandwindows.h src/waylandwindows.cpp
    src/wording.h src/wording.cpp
    "${common_dir}/builtinscreen.h"
    "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
    "${common_dir}/accesschoices.h" "${common_dir}/accesschoices.cpp"
    "${common_dir}/desktoplook.h" "${common_dir}/desktoplook.cpp"
    "${common_dir}/searchtext.h" "${common_dir}/searchtext.cpp"
    "${common_dir}/icontile.h" "${common_dir}/icontile.cpp"
    "${common_dir}/iconprovider.h" "${common_dir}/iconprovider.cpp"
    "${common_dir}/onewindow.h" "${common_dir}/onewindow.cpp"
    "${common_dir}/personname.h" "${common_dir}/personname.cpp"
    "${common_dir}/windowseen.h" "${common_dir}/windowseen.cpp"
)
set(processing_qml
    qml/Main.qml
    qml/ProcessingView.qml
    qml/MeterTile.qml
    qml/Graph.qml
    qml/ListHeading.qml
    qml/ActivityRow.qml
    qml/Details.qml
    qml/PillButton.qml
)
# The QML files sit at the module's top, not in qml/.
foreach(file ${processing_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

# The module, as a static library that the program and the tests link.
qt_add_library(mfruitprocessing STATIC)
qt_add_qml_module(mfruitprocessing
    URI MFruit.Processing
    VERSION 1.0
    SOURCES ${processing_sources}
    QML_FILES ${processing_qml}
    # ActivityList is a QAbstractListModel, which QtQml.Models describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
qt6_generate_wayland_protocol_client_sources(mfruitprocessing
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml"
)
target_include_directories(mfruitprocessing PUBLIC src "${common_dir}")
target_compile_options(mfruitprocessing PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitprocessing PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(mfruitprocessing PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick Qt6::WaylandClient
    PRIVATE PkgConfig::GIO)
typing_rule(mfruitprocessing)

qt_add_executable(mfruit-processing src/main.cpp)
target_compile_options(mfruit-processing PRIVATE -Wall -Wextra)
target_compile_definitions(mfruit-processing PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    MFRUITOS_PROCESSING_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruit-processing PRIVATE mfruitprocessing mfruitprocessingplugin Qt6::Gui Qt6::Qml)

install(TARGETS mfruit-processing RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES org.mfruitos.Processing.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES org.mfruitos.Processing.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
install(FILES mfruit-processing.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    # A computer, buses, and stand-ins for systemd, mfruitos-core and the
    # compositor of the tests' own.
    add_library(processingtests STATIC
        tests/testcomputer.h tests/testcomputer.cpp
        tests/testbus.h tests/testbus.cpp
        tests/mocks.h)
    target_include_directories(processingtests PUBLIC tests "${common_dir}/tests")
    target_compile_options(processingtests PRIVATE -Wall -Wextra)
    target_link_libraries(processingtests PUBLIC mfruitprocessing Qt6::DBus)

    # Reading /proc and /sys.
    qt_add_executable(tst_procreader tests/tst_procreader.cpp)
    target_link_libraries(tst_procreader PRIVATE processingtests Qt6::Test)
    add_test(NAME procreader COMMAND tst_procreader)
    # Whose a process is, from its control group.
    qt_add_executable(tst_units tests/tst_units.cpp)
    target_link_libraries(tst_units PRIVATE processingtests Qt6::Test)
    add_test(NAME units COMMAND tst_units)
    # Adding up.
    qt_add_executable(tst_tally tests/tst_tally.cpp)
    target_link_libraries(tst_tally PRIVATE processingtests Qt6::Test)
    add_test(NAME tally COMMAND tst_tally)
    # Which screens are built in.
    qt_add_executable(tst_builtinscreen tests/tst_builtinscreen.cpp)
    target_link_libraries(tst_builtinscreen PRIVATE processingtests Qt6::Gui Qt6::Test)
    add_test(NAME builtinscreen COMMAND tst_builtinscreen)
    # The list and its order.
    qt_add_executable(tst_activitylist tests/tst_activitylist.cpp)
    target_link_libraries(tst_activitylist PRIVATE processingtests Qt6::Test)
    add_test(NAME activitylist COMMAND tst_activitylist)
    # The figures, and how numbers read.
    qt_add_executable(tst_meter tests/tst_meter.cpp)
    target_link_libraries(tst_meter PRIVATE processingtests Qt6::Test)
    add_test(NAME meter COMMAND tst_meter)
    qt_add_executable(tst_wording tests/tst_wording.cpp)
    target_link_libraries(tst_wording PRIVATE processingtests Qt6::Test)
    add_test(NAME wording COMMAND tst_wording)
    # All of it together, and ending an app; skipped without dbus-daemon.
    qt_add_executable(tst_activity tests/tst_activity.cpp)
    target_link_libraries(tst_activity PRIVATE processingtests Qt6::Test)
    add_test(NAME activity COMMAND tst_activity)
    # It says its version without a screen.
    add_test(NAME version COMMAND mfruit-processing --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "mfruit-processing ${PROJECT_VERSION}")
endif()

# Every QML file of the module: the file lists what qt_add_qml_module knows of
# its imports, and any warning fails.
if(BUILD_TESTING AND MFRUITOS_QML_IMPORT_PATH)
    add_test(NAME qmllint
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitprocessing.rsp")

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
    qt_add_executable(tst_qml tests/tst_qml.cpp)
    add_dependencies(tst_qml test-schemas)
    target_link_libraries(tst_qml PRIVATE processingtests mfruitprocessing mfruitprocessingplugin
        Qt6::DBus Qt6::Qml Qt6::QuickTest)
    target_compile_definitions(tst_qml PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml" TEST_SCHEMAS="${test_schemas}")
    add_test(NAME qml COMMAND tst_qml)
    set_tests_properties(qml PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")
endif()
