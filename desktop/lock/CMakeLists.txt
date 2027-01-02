# mfruitos-lock: mfruit-lock, the lock screen. A C++ program; its views are the
# QML module MFruit.Lock, which the build links into it. It gives its windows
# their role through QtWaylandClient's private headers, so it is built again
# for each version of Qt. Needs Qt 6.8, as Debian Trixie ships it, and the
# MFruit QML module (mfruitos-theme) at run time.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-lock VERSION 0.9 LANGUAGES C CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick WaylandClient)
find_package(PkgConfig REQUIRED)
# GSettings, for how the desktop looks; udev, for the keyboards connected.
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
find_path(PAM_INCLUDE_DIR security/pam_appl.h REQUIRED)
find_library(PAM_LIBRARY pam REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# The build tree holds the module's qmldir and types, for qmllint and the
# QML tests.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules the lock screen imports that are not
# Qt's: the directory that holds MFruit/ (desktop/themes in this repository).
# With it set, `ctest` lints every QML file, fails on any warning, and runs
# the QML tests.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint and tests")
# What it shares with the login screen and the apps (desktop/common).
set(common_dir "${CMAKE_CURRENT_SOURCE_DIR}/../common")

set(lock_sources
    src/logging.h src/logging.cpp
    src/pam.h src/pam.cpp
    src/passcode.h src/passcode.cpp
    src/passwordcheck.h src/passwordcheck.cpp
    src/secret.h
    src/sessionlock.h src/sessionlock.cpp
    "${common_dir}/accesschoices.h" "${common_dir}/accesschoices.cpp"
    "${common_dir}/account.h" "${common_dir}/account.cpp"
    "${common_dir}/desktoplook.h" "${common_dir}/desktoplook.cpp"
    "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
    "${common_dir}/keyboarddevices.h" "${common_dir}/keyboarddevices.cpp"
    "${common_dir}/keyboards.h"
    "${common_dir}/personname.h" "${common_dir}/personname.cpp"
    "${common_dir}/personpicture.h" "${common_dir}/personpicture.cpp"
    "${common_dir}/trywait.h" "${common_dir}/trywait.cpp"
)
set(lock_qml
    qml/Look.qml
    qml/LockBackdrop.qml
    qml/LockWindow.qml
    qml/LockScreen.qml
    "${common_dir}/qml/login/Avatar.qml"
    "${common_dir}/qml/login/ClockFace.qml"
    "${common_dir}/qml/login/EntryPlaces.qml"
    "${common_dir}/qml/login/LinkButton.qml"
    "${common_dir}/qml/login/PasscodePane.qml"
    "${common_dir}/qml/login/PasswordField.qml"
    "${common_dir}/qml/login/ScreenKeyboard.qml"
    "${common_dir}/qml/login/WaitPane.qml"
)
# The QML files sit at the module's top, not in qml/.
foreach(file ${lock_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

# The module, as a static library that the program and the tests link.
qt_add_library(mfruitlock STATIC)
qt_add_qml_module(mfruitlock
    URI MFruit.Lock
    VERSION 1.0
    SOURCES ${lock_sources}
    QML_FILES ${lock_qml}
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
qt6_generate_wayland_protocol_client_sources(mfruitlock
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/protocols/ext-session-lock-v1.xml"
)
target_include_directories(mfruitlock PUBLIC src "${common_dir}" "${CMAKE_CURRENT_BINARY_DIR}"
    PRIVATE "${PAM_INCLUDE_DIR}")
target_compile_options(mfruitlock PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitlock PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(mfruitlock
    PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick Qt6::WaylandClient Qt6::WaylandClientPrivate
    PRIVATE PkgConfig::GIO PkgConfig::UDEV PkgConfig::WAYLAND_CLIENT "${PAM_LIBRARY}")

qt_add_executable(mfruit-lock src/main.cpp)
target_compile_options(mfruit-lock PRIVATE -Wall -Wextra)
target_compile_definitions(mfruit-lock PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    MFRUITOS_LOCK_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruit-lock PRIVATE mfruitlock mfruitlockplugin Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick)

install(TARGETS mfruit-lock RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES pam/mfruitos-lock DESTINATION "${CMAKE_INSTALL_FULL_SYSCONFDIR}/pam.d")
install(FILES systemd/mfruitos-lock.service DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/systemd/user")
install(FILES mfruit-lock.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    # One password at a time, and nothing of it left.
    qt_add_executable(tst_passwordcheck tests/tst_passwordcheck.cpp)
    target_link_libraries(tst_passwordcheck PRIVATE mfruitlock Qt6::Test)
    add_test(NAME passwordcheck COMMAND tst_passwordcheck)
    # Who it is, and whether they have a password.
    qt_add_executable(tst_account tests/tst_account.cpp)
    target_link_libraries(tst_account PRIVATE mfruitlock Qt6::Test)
    add_test(NAME account COMMAND tst_account)
    # The question to PAM, with files of the test's own.
    qt_add_executable(tst_pam tests/tst_pam.cpp)
    target_link_libraries(tst_pam PRIVATE mfruitlock Qt6::Test)
    add_test(NAME pam COMMAND tst_pam)
    # How long the next try has to wait.
    qt_add_executable(tst_trywait tests/tst_trywait.cpp)
    target_link_libraries(tst_trywait PRIVATE mfruitlock Qt6::Test)
    add_test(NAME trywait COMMAND tst_trywait)
    # It says its version without a screen.
    add_test(NAME version COMMAND mfruit-lock --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "mfruit-lock ${PROJECT_VERSION}")
endif()

# Every QML file of the module: the file lists what qt_add_qml_module knows of
# its imports, and any warning fails.
if(BUILD_TESTING AND MFRUITOS_QML_IMPORT_PATH)
    add_test(NAME qmllint
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitlock.rsp")

    # GNOME's settings as the tests have them, compiled.
    pkg_get_variable(COMPILE_SCHEMAS gio-2.0 glib_compile_schemas)
    set(test_schemas "${CMAKE_BINARY_DIR}/schemas")
    add_custom_command(OUTPUT "${test_schemas}/gschemas.compiled"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${test_schemas}"
        COMMAND "${COMPILE_SCHEMAS}" --strict "--targetdir=${test_schemas}" "${common_dir}/tests/schemas"
        DEPENDS "${common_dir}/tests/schemas/org.mfruitos.test.gschema.xml"
        VERBATIM)
    add_custom_target(test-schemas DEPENDS "${test_schemas}/gschemas.compiled")

    # The lock screen driven with the keyboard and the mouse, off screen (Qt
    # Quick Test): tests/qml/tst_*.qml.
    find_package(Qt6 6.8 REQUIRED COMPONENTS QuickTest)
    qt_add_executable(tst_qml tests/tst_qml.cpp)
    add_dependencies(tst_qml test-schemas)
    target_link_libraries(tst_qml PRIVATE mfruitlock mfruitlockplugin Qt6::Qml Qt6::QuickTest)
    target_compile_definitions(tst_qml PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml" TEST_SCHEMAS="${test_schemas}")
    add_test(NAME qml COMMAND tst_qml)
    set_tests_properties(qml PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")
endif()
