# mfruitos-gpio: mfruit-gpio, GPIO & Sensors. A C++ program with its views in
# the QML module MFruit.Gpio, which the build links into it, and its helper in
# Python (helper/), which has the pins. Needs Qt 6.8, as Debian Trixie ships
# it, and at run time the MFruit QML module (mfruitos-theme) and GPIO Zero.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-gpio VERSION 0.5 LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
find_package(PkgConfig REQUIRED)
# GSettings, for how the desktop looks.
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# The build tree holds the module's qmldir and types, for qmllint and the
# QML tests.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules it imports that are not Qt's: the
# directory that holds MFruit/ (desktop/themes in this repository). With it
# set, `ctest` lints every QML file, fails on any warning, and runs the QML
# tests.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint and tests")
# What it shares with Settings, mFruit Store and the shell: desktop/common,
# and common/ beside the source in the package.
set(MFRUITOS_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../desktop/common" CACHE PATH "desktop/common")
set(common_dir "${MFRUITOS_COMMON_DIR}")

set(gpio_sources
    src/logging.h src/logging.cpp
    src/helper.h src/helper.cpp
    src/pinlist.h src/pinlist.cpp
    src/board.h src/board.cpp
    src/history.h src/history.cpp
    src/i2c.h src/i2c.cpp
    src/programs.h src/programs.cpp
    src/bench.h src/bench.cpp
    "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
    "${common_dir}/desktoplook.h" "${common_dir}/desktoplook.cpp"
    "${common_dir}/onewindow.h" "${common_dir}/onewindow.cpp"
)
set(gpio_qml
    qml/Main.qml
    qml/GpioView.qml
    qml/PinsPage.qml
    qml/HeaderView.qml
    qml/PinCell.qml
    qml/PinDetail.qml
    qml/SensorsPage.qml
    qml/GraphCard.qml
    qml/BoardView.qml
    qml/SpaceView.qml
    qml/NumbersView.qml
    qml/XyView.qml
    qml/WayCard.qml
    qml/ControlCard.qml
    qml/ChoiceRow.qml
    qml/ProgramCard.qml
    qml/Message.qml
    qml/PillButton.qml
)
# The QML files sit at the module's top, not in qml/.
foreach(file ${gpio_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

# The module, as a static library that the program and the tests link.
qt_add_library(mfruitgpio STATIC)
qt_add_qml_module(mfruitgpio
    URI MFruit.Gpio
    VERSION 1.0
    SOURCES ${gpio_sources}
    QML_FILES ${gpio_qml}
    # PinList is a QAbstractListModel, which QtQml.Models describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
target_include_directories(mfruitgpio PUBLIC src "${common_dir}")
target_compile_options(mfruitgpio PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitgpio PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(mfruitgpio PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick
    PRIVATE PkgConfig::GIO)

qt_add_executable(mfruit-gpio src/main.cpp)
target_compile_options(mfruit-gpio PRIVATE -Wall -Wextra)
target_compile_definitions(mfruit-gpio PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    MFRUITOS_GPIO_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruit-gpio PRIVATE mfruitgpio mfruitgpioplugin Qt6::Gui Qt6::Qml)

install(TARGETS mfruit-gpio RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(DIRECTORY helper/ DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruit-gpio"
    FILES_MATCHING PATTERN "*.py" PATTERN "__pycache__" EXCLUDE)
install(FILES org.mfruitos.Gpio.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES org.mfruitos.Gpio.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
install(FILES mfruit-gpio.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    # The pins: what each is, and whether it can be used.
    qt_add_executable(tst_pinlist tests/tst_pinlist.cpp)
    target_link_libraries(tst_pinlist PRIVATE mfruitgpio Qt6::Test)
    add_test(NAME pinlist COMMAND tst_pinlist)
    # The last minute of a sensor, as lines.
    qt_add_executable(tst_history tests/tst_history.cpp)
    target_link_libraries(tst_history PRIVATE mfruitgpio Qt6::Test)
    add_test(NAME history COMMAND tst_history)
    # Saving the programs for Thonny.
    qt_add_executable(tst_programs tests/tst_programs.cpp)
    target_link_libraries(tst_programs PRIVATE mfruitgpio Qt6::Test)
    add_test(NAME programs COMMAND tst_programs)
    # The real helper as a process, on mock pins; skipped without GPIO Zero.
    qt_add_executable(tst_helper tests/tst_helper.cpp)
    target_link_libraries(tst_helper PRIVATE mfruitgpio Qt6::Test)
    target_compile_definitions(tst_helper PRIVATE HELPER="${CMAKE_CURRENT_SOURCE_DIR}/helper/helper.py")
    add_test(NAME helper COMMAND tst_helper)
    set_tests_properties(helper PROPERTIES ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")

    # Stand-ins for the helper and for the services, on a bus of the tests'
    # own; skipped without dbus-daemon.
    add_library(gpiotests STATIC tests/standins.h
        "${common_dir}/tests/testbus.h" "${common_dir}/tests/testbus.cpp")
    target_include_directories(gpiotests PUBLIC tests "${common_dir}/tests")
    target_compile_options(gpiotests PRIVATE -Wall -Wextra)
    target_link_libraries(gpiotests PUBLIC mfruitgpio Qt6::DBus Qt6::Gui)
    qt_add_executable(tst_bench tests/tst_bench.cpp)
    target_link_libraries(tst_bench PRIVATE gpiotests Qt6::Test)
    add_test(NAME bench COMMAND tst_bench)
    # It says its version without a screen.
    add_test(NAME version COMMAND mfruit-gpio --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "mfruit-gpio ${PROJECT_VERSION}")
endif()

# Every QML file of the module: the file lists what qt_add_qml_module knows of
# its imports, and any warning fails.
if(BUILD_TESTING AND MFRUITOS_QML_IMPORT_PATH)
    add_test(NAME qmllint
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitgpio.rsp")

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
    target_link_libraries(tst_qml PRIVATE gpiotests mfruitgpioplugin Qt6::DBus Qt6::Qml Qt6::QuickTest)
    target_compile_definitions(tst_qml PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml" TEST_SCHEMAS="${test_schemas}")
    # Each file as a test of its own, so that they can run side by side.
    foreach(name pins sensors)
        add_test(NAME qml-${name} COMMAND tst_qml -input "${CMAKE_CURRENT_SOURCE_DIR}/tests/qml/tst_${name}.qml")
    endforeach()
    set_tests_properties(qml-pins qml-sensors PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")

    # The program: mfruit-gpio's main() with the real helper on mock pins,
    # started, closed and killed by tst_program; skipped without dbus-daemon or
    # GPIO Zero.
    qt_add_executable(testgpio src/main.cpp tests/testprogram.cpp)
    target_compile_definitions(testgpio PRIVATE MFRUITOS_GPIO_VERSION="${PROJECT_VERSION}")
    target_link_libraries(testgpio PRIVATE mfruitgpio mfruitgpioplugin Qt6::Gui Qt6::Qml)
    qt_add_executable(tst_program tests/tst_program.cpp)
    add_dependencies(tst_program testgpio)
    target_compile_definitions(tst_program PRIVATE GPIO_PROGRAM="$<TARGET_FILE:testgpio>"
        HELPER="${CMAKE_CURRENT_SOURCE_DIR}/helper/helper.py")
    target_link_libraries(tst_program PRIVATE gpiotests Qt6::DBus Qt6::Test)
    add_test(NAME program COMMAND tst_program)
    set_tests_properties(program PROPERTIES ENVIRONMENT "QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")
endif()
