# mfruitos-greeter: the QML module MFruit.Greeter (the greetd client, the
# user list, power, and the login screen), the greeter's main QML file and
# its launchers. Needs Qt 6.8, as Debian Trixie ships it.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-greeter VERSION 0.22 LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick Network DBus)
find_package(PkgConfig REQUIRED)
# udev, for the keyboards connected.
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
qt_standard_project_setup(REQUIRES 6.8)
include(GNUInstallDirs)

# Where Qt looks for QML modules: lib/<multiarch>/qt6/qml on Debian.
set(MFRUITOS_QML_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml" CACHE PATH "QML module directory, relative to the prefix")
# The build tree mirrors it, so tests can import MFruit.Greeter from build/qml.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules the greeter imports that are not Qt's:
# the directory that holds MFruit/ (desktop/themes in this repository). With
# it set, `ctest` lints every QML file and fails on any warning.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint")

# What the login screen shares with the shell and the lock screen
# (desktop/common).
set(common_dir "${CMAKE_CURRENT_SOURCE_DIR}/../common")

set(greeter_qml
    qml/LoginScreen.qml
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
foreach(file ${greeter_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

qt_add_qml_module(mfruitgreeter
    URI MFruit.Greeter
    VERSION 1.0
    PLUGIN_TARGET mfruitgreeter
    SOURCES
        src/greetdclient.h src/greetdclient.cpp
        src/usermodel.h src/usermodel.cpp
        src/power.h src/power.cpp
        src/paneltouch.h src/paneltouch.cpp
        "${common_dir}/keyboards.h"
        "${common_dir}/keyboarddevices.h" "${common_dir}/keyboarddevices.cpp"
        "${common_dir}/personname.h" "${common_dir}/personname.cpp"
        "${common_dir}/personpicture.h" "${common_dir}/personpicture.cpp"
        "${common_dir}/trywait.h" "${common_dir}/trywait.cpp"
    QML_FILES ${greeter_qml}
    # UserModel is a QAbstractListModel, which QtQml.Models describes.
    # PanelTouch takes a window, which QtQuick describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
target_include_directories(mfruitgreeter PRIVATE src "${common_dir}")
target_compile_options(mfruitgreeter PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitgreeter PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(mfruitgreeter PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::DBus
    PkgConfig::UDEV)

set(module_dir "${MFRUITOS_QML_DIR}/MFruit/Greeter")
install(TARGETS mfruitgreeter LIBRARY DESTINATION "${module_dir}")
install(FILES
    "${QT_QML_OUTPUT_DIRECTORY}/MFruit/Greeter/qmldir"
    "${QT_QML_OUTPUT_DIRECTORY}/MFruit/Greeter/mfruitgreeter.qmltypes"
    DESTINATION "${module_dir}")
install(FILES Main.qml DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruitos-greeter")
install(PROGRAMS mfruitos-greeter DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(PROGRAMS greeter-session boot-to-desktop plymouth-quit start-greetd DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/mfruitos-greeter")

if(MFRUITOS_QML_IMPORT_PATH)
    enable_testing()
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    set(CMAKE_AUTOMOC ON)
    # Its own copy: a QML module cannot be linked into a program.
    add_executable(tst_paneltouch tests/tst_paneltouch.cpp src/paneltouch.h src/paneltouch.cpp)
    target_include_directories(tst_paneltouch PRIVATE src)
    target_link_libraries(tst_paneltouch PRIVATE Qt6::Quick Qt6::Test)
    add_test(NAME paneltouch COMMAND tst_paneltouch)
    set_tests_properties(paneltouch PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME qmllint-module
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitgreeter.rsp")
    add_test(NAME qmllint-main
        COMMAND Qt6::qmllint --max-warnings 0 -I "${QT_QML_OUTPUT_DIRECTORY}" -I "${MFRUITOS_QML_IMPORT_PATH}"
                "${CMAKE_CURRENT_SOURCE_DIR}/Main.qml")
endif()
