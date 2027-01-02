# mfruitos-shell: the QML module MFruit.Shell (the apps and their windows,
# the dock's model, the home screen's layout, search for apps, the shell on
# D-Bus, the network, Bluetooth, power and volume for the status bar and
# Control Centre, light and dark, the session's power, and the notification
# server), the shell's QML files, its launcher, its systemd user service and
# its settings. Needs Qt 6.8, as Debian Trixie ships it.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-shell VERSION 0.69 LANGUAGES C CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus WaylandClient)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
# GSettings, for how the desktop looks and the on-screen keyboard.
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
# udev, for the keyboards connected.
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
# Which keyboard layouts can type Latin letters.
pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
# ALSA, for the sound of a screen on HDMI.
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
# polkit's library for authentication agents, for the password prompt.
pkg_check_modules(POLKIT REQUIRED IMPORTED_TARGET polkit-agent-1)
# GNOME's library for prompts, for the one that opens the saved passwords.
pkg_check_modules(GCR REQUIRED IMPORTED_TARGET gcr-4)
# The compositor's client library, for the screens, and its scanner.
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# Where Qt looks for QML modules: lib/<multiarch>/qt6/qml on Debian.
set(MFRUITOS_QML_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml" CACHE PATH "QML module directory, relative to the prefix")
# The build tree mirrors it, so tests can import MFruit.Shell from build/qml.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules the shell imports that are not Qt's:
# the directory that holds MFruit/ (desktop/themes in this repository). With
# it set, `ctest` lints every QML file and fails on any warning.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint")

# What the shell shares with the login screen, Settings and mFruit Store
# (desktop/common).
set(common_dir "${CMAKE_CURRENT_SOURCE_DIR}/../common")
# outputprotocol: wlr-output-management, for how several screens work
# together.
include("${common_dir}/outputprotocol.cmake")
# typingrule.h: the on-screen keyboard only for a text field.
include("${common_dir}/typingrule.cmake")

# The C++ the module and its tests share.
set(shell_sources
    src/logging.h src/logging.cpp
    src/apps.h src/apps.cpp
    src/pinned.h src/pinned.cpp
    src/homelayout.h src/homelayout.cpp
    src/appsearch.h src/appsearch.cpp
    src/appunits.h src/appunits.cpp
    src/recency.h src/frontwindow.h src/fillscreen.h
    src/leftfull.h src/leftfull.cpp
    src/notifications.h src/notifications.cpp
    src/quiethours.h src/quiethours.cpp
    src/appearance.h src/appearance.cpp
    src/labwcfile.h src/labwcfile.cpp
    src/inputsettings.h src/inputsettings.cpp
    src/brightness.h src/brightness.cpp
    src/keyboard.h src/keyboard.cpp
    "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
    "${common_dir}/desktoplook.h" "${common_dir}/desktoplook.cpp"
    "${common_dir}/accesschoices.h" "${common_dir}/accesschoices.cpp"
    "${common_dir}/inputchoices.h" "${common_dir}/inputchoices.cpp"
    "${common_dir}/notificationchoices.h" "${common_dir}/notificationchoices.cpp"
    "${common_dir}/deskchoices.h" "${common_dir}/deskchoices.cpp"
    src/windowsettings.h src/windowsettings.cpp
    "${common_dir}/keyboardlayouts.h" "${common_dir}/keyboardlayouts.cpp"
    "${common_dir}/searchtext.h" "${common_dir}/searchtext.cpp"
    "${common_dir}/restchoices.h" "${common_dir}/restchoices.cpp"
    "${common_dir}/lockchoices.h" "${common_dir}/lockchoices.cpp"
    "${common_dir}/account.h" "${common_dir}/account.cpp"
    "${common_dir}/personname.h" "${common_dir}/personname.cpp"
    "${common_dir}/wallclock.h" "${common_dir}/wallclock.cpp"
    "${common_dir}/keyboarddevices.h" "${common_dir}/keyboarddevices.cpp"
    src/bluetooth.h src/bluetooth.cpp
    src/sessioncontrol.h src/sessioncontrol.cpp
    src/rfkill.h src/rfkill.cpp
    "${common_dir}/icontile.h" "${common_dir}/icontile.cpp"
    src/passwordagent.h src/passwordagent.cpp
    src/polkitagent.h src/polkitagent.cpp
    src/keyringagent.h src/keyringagent.cpp
    src/keyringkey.h src/keyringkey.cpp
    src/keyringprompter.h src/keyringprompter.cpp
    "${common_dir}/trywait.h" "${common_dir}/trywait.cpp"
    src/screensound.h src/screensound.cpp
    src/hdmiports.h src/hdmiports.cpp
    src/speakersound.h src/speakersound.cpp
    src/rest.h src/rest.cpp
    src/locker.h src/locker.cpp
    src/hatbutton.h src/hatbutton.cpp
    src/securitywarnings.h src/securitywarnings.cpp
    src/startupapps.h src/startupapps.cpp
)

# The sound, for the status bar and Control Centre.
set(volume_sources
    src/volume.h src/volume.cpp
    "${common_dir}/soundlogic.h" "${common_dir}/soundlogic.cpp"
    "${common_dir}/soundserver.h" "${common_dir}/soundserver.cpp"
)

qt_add_qml_module(mfruitshell
    URI MFruit.Shell
    VERSION 1.0
    PLUGIN_TARGET mfruitshell
    # The plugin class is in src/plugin.cpp: it adds the icon provider.
    NO_GENERATE_PLUGIN_SOURCE
    NO_PLUGIN_OPTIONAL
    CLASS_NAME MFruitShellPlugin
    SOURCES
        src/plugin.cpp
        ${shell_sources}
        src/dbusutil.h
        "${common_dir}/iconprovider.h" "${common_dir}/iconprovider.cpp"
        src/windows.h src/windows.cpp
        src/restscreens.h src/restscreens.cpp
        src/dockapps.h src/dockapps.cpp
        src/network.h src/network.cpp
        src/power.h src/power.cpp
        ${volume_sources}
        src/displays.h src/displays.cpp
        "${common_dir}/displaylogic.h" "${common_dir}/displaylogic.cpp"
        "${common_dir}/displayserver.h" "${common_dir}/displayserver.cpp"
        src/shellservice.h src/shellservice.cpp
        src/firstframe.h src/firstframe.cpp
        src/inputregion.h src/inputregion.cpp
    # The models are QAbstractListModels, which QtQml.Models describes;
    # FirstFrame and InputRegion take a QQuickWindow, which QtQuick describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
)
qt6_generate_wayland_protocol_client_sources(mfruitshell
    FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml
        ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-output-power-management-unstable-v1.xml
        ${CMAKE_CURRENT_SOURCE_DIR}/protocols/ext-idle-notify-v1.xml
)
target_include_directories(mfruitshell PRIVATE src "${common_dir}")
target_compile_options(mfruitshell PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitshell PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    MFRUITOS_SHELL_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruitshell PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::WaylandClient PkgConfig::PULSE PkgConfig::GIO
    PkgConfig::UDEV PkgConfig::XKBCOMMON PkgConfig::POLKIT PkgConfig::GCR PkgConfig::ALSA outputprotocol)
typing_rule(mfruitshell)

set(module_dir "${MFRUITOS_QML_DIR}/MFruit/Shell")
install(TARGETS mfruitshell LIBRARY DESTINATION "${module_dir}")
install(FILES
    "${QT_QML_OUTPUT_DIRECTORY}/MFruit/Shell/qmldir"
    "${QT_QML_OUTPUT_DIRECTORY}/MFruit/Shell/mfruitshell.qmltypes"
    DESTINATION "${module_dir}")

set(shell_qml Main.qml ShellWindow.qml Background.qml Wallpaper.qml HomeLabel.qml StatusBar.qml StatusBarContent.qml
    StatusButton.qml WindowButtons.qml StatusMenu.qml StatusMenuPanel.qml Dock.qml DockFront.qml DockDrag.qml DockMenu.qml DockMenuPanel.qml DockShelf.qml
    DockSlot.qml Entrance.qml HomeScreen.qml
    HomeCell.qml FolderIcon.qml FolderView.qml HomeFolder.qml HomeDrag.qml Search.qml SearchPanel.qml ShellBackdrop.qml Switcher.qml
    SwitcherPanel.qml ControlCentre.qml ControlCentrePanel.qml CentreButton.qml CentreIcon.qml CentreLevel.qml CentreSurface.qml SoundList.qml
    Banners.qml BannerCard.qml BannerStack.qml
    NotificationCentre.qml NotificationList.qml PasswordPrompt.qml PasswordPanel.qml KeyringScreen.qml KeyringPanel.qml
    ScreensChoices.qml
    ScreensQuestion.qml MirrorRoom.qml PowerChoices.qml PowerQuestion.qml PowerScreen.qml RestCover.qml RestBlack.qml KeyboardHide.qml
    KeyboardHideButton.qml sizes.js
    # Shared with Settings and the login and lock screens; here links to them,
    # for the tests.
    "${common_dir}/qml/ScreensPicture.qml"
    "${common_dir}/qml/login/LinkButton.qml"
    "${common_dir}/qml/login/PasscodePane.qml"
    "${common_dir}/qml/login/PasswordField.qml"
    "${common_dir}/qml/login/WaitPane.qml")
install(FILES home.json DESTINATION "${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/mfruitos")
install(FILES ${shell_qml} DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruitos-shell")
install(FILES terminal-light.xresources terminal-dark.xresources
    DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruitos-shell")
install(PROGRAMS mfruit-shell DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES systemd/mfruit-shell.service DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/systemd/user")
install(FILES "${common_dir}/schemas/org.mfruitos.desktop.a11y.gschema.xml"
    "${common_dir}/schemas/org.mfruitos.desktop.input.gschema.xml"
    "${common_dir}/schemas/org.mfruitos.desktop.notifications.gschema.xml"
    "${common_dir}/schemas/org.mfruitos.desktop.dock.gschema.xml"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/glib-2.0/schemas")
install(FILES shell.conf DESTINATION "${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/mfruitos")

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    # GNOME's settings as the tests have them, compiled.
    pkg_get_variable(COMPILE_SCHEMAS gio-2.0 glib_compile_schemas)
    set(test_schemas "${CMAKE_BINARY_DIR}/schemas")
    add_custom_command(OUTPUT "${test_schemas}/gschemas.compiled"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${test_schemas}"
        COMMAND "${CMAKE_COMMAND}" -E copy "${common_dir}/tests/schemas/org.mfruitos.test.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.a11y.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.input.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.notifications.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.dock.gschema.xml" "${test_schemas}"
        COMMAND "${COMPILE_SCHEMAS}" --strict "${test_schemas}"
        DEPENDS "${common_dir}/tests/schemas/org.mfruitos.test.gschema.xml" "${common_dir}/schemas/org.mfruitos.desktop.a11y.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.input.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.notifications.gschema.xml"
                "${common_dir}/schemas/org.mfruitos.desktop.dock.gschema.xml"
        VERBATIM)
    add_custom_target(test-schemas DEPENDS "${test_schemas}/gschemas.compiled")
    foreach(name apps home notifications quiethours controls inputsettings windowsettings icons password screensound speakersound rest locker windows startupapps)
        qt_add_executable(tst_${name} tests/tst_${name}.cpp ${shell_sources})
        target_include_directories(tst_${name} PRIVATE src "${common_dir}")
        target_compile_definitions(tst_${name} PRIVATE MFRUITOS_SHELL_VERSION="${PROJECT_VERSION}"
            TEST_SCHEMAS="${test_schemas}")
        add_dependencies(tst_${name} test-schemas)
        target_link_libraries(tst_${name} PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Test PkgConfig::GIO
            PkgConfig::UDEV PkgConfig::XKBCOMMON PkgConfig::POLKIT PkgConfig::GCR PkgConfig::PULSE PkgConfig::ALSA)
        add_test(NAME ${name} COMMAND tst_${name})
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
    # The button of a HAT, with a pipe in its place.
    qt_add_executable(tst_hatbutton tests/tst_hatbutton.cpp src/logging.h src/logging.cpp
        src/hatbutton.h src/hatbutton.cpp)
    target_include_directories(tst_hatbutton PRIVATE src)
    target_link_libraries(tst_hatbutton PRIVATE Qt6::Core Qt6::Qml Qt6::Test PkgConfig::UDEV)
    add_test(NAME hatbutton COMMAND tst_hatbutton)
    # The warnings, from a service of the test's own.
    qt_add_executable(tst_securitywarnings tests/tst_securitywarnings.cpp src/logging.h src/logging.cpp
        src/securitywarnings.h src/securitywarnings.cpp src/notifications.h src/notifications.cpp
        src/apps.h src/apps.cpp src/quiethours.h src/quiethours.cpp
        "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
        "${common_dir}/notificationchoices.h" "${common_dir}/notificationchoices.cpp"
        "${common_dir}/wallclock.h" "${common_dir}/wallclock.cpp"
        "${common_dir}/tests/testbus.h" "${common_dir}/tests/testbus.cpp")
    target_include_directories(tst_securitywarnings PRIVATE src "${common_dir}" "${common_dir}/tests")
    target_compile_definitions(tst_securitywarnings PRIVATE MFRUITOS_SHELL_VERSION="${PROJECT_VERSION}")
    target_link_libraries(tst_securitywarnings PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Test PkgConfig::GIO)
    add_test(NAME securitywarnings COMMAND tst_securitywarnings)
    # The prompt for saved passwords, as programs ask for it, and as the
    # real gnome-keyring does, on a bus and in a home of the test's own.
    qt_add_executable(tst_keyring tests/tst_keyring.cpp src/logging.h src/logging.cpp
        src/keyringagent.h src/keyringagent.cpp src/keyringkey.h src/keyringkey.cpp
        src/keyringprompter.h src/keyringprompter.cpp
        "${common_dir}/tests/testbus.h" "${common_dir}/tests/testbus.cpp")
    target_include_directories(tst_keyring PRIVATE src "${common_dir}/tests")
    target_link_libraries(tst_keyring PRIVATE Qt6::Core Qt6::Qml Qt6::DBus Qt6::Test PkgConfig::GCR)
    add_test(NAME keyring COMMAND tst_keyring)
    # Ending an app, against a systemd of the test's own.
    qt_add_executable(tst_appunits tests/tst_appunits.cpp ${shell_sources}
        "${common_dir}/tests/testbus.h" "${common_dir}/tests/testbus.cpp")
    target_include_directories(tst_appunits PRIVATE src "${common_dir}" "${common_dir}/tests")
    target_compile_definitions(tst_appunits PRIVATE MFRUITOS_SHELL_VERSION="${PROJECT_VERSION}")
    target_link_libraries(tst_appunits PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Test PkgConfig::GIO
        PkgConfig::UDEV PkgConfig::XKBCOMMON PkgConfig::POLKIT PkgConfig::GCR PkgConfig::PULSE PkgConfig::ALSA)
    add_test(NAME appunits COMMAND tst_appunits)
    # The sound against a PulseAudio of the test's own; skipped without it.
    qt_add_executable(tst_volume tests/tst_volume.cpp src/logging.h src/logging.cpp ${volume_sources}
        "${common_dir}/tests/mocksound.h" "${common_dir}/tests/mocksound.cpp")
    target_include_directories(tst_volume PRIVATE src "${common_dir}" "${common_dir}/tests")
    target_link_libraries(tst_volume PRIVATE Qt6::Core Qt6::Qml Qt6::Test PkgConfig::PULSE)
    add_test(NAME volume COMMAND tst_volume)
    # When text is typed, against a Wayland compositor of the test's own.
    pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
    typing_rule_test()
endif()

if(MFRUITOS_QML_IMPORT_PATH)
    enable_testing()
    # Every QML file but ShellWindow.qml, which alone uses the layer-shell
    # module, whose types Debian's package does not describe.
    foreach(file Main.qml Background.qml Wallpaper.qml HomeLabel.qml StatusBar.qml StatusBarContent.qml StatusButton.qml WindowButtons.qml
                 StatusMenu.qml
                 StatusMenuPanel.qml Dock.qml DockFront.qml DockDrag.qml DockMenu.qml DockMenuPanel.qml DockShelf.qml DockSlot.qml Entrance.qml
                 HomeScreen.qml HomeCell.qml
                 FolderIcon.qml FolderView.qml HomeFolder.qml HomeDrag.qml Search.qml SearchPanel.qml ShellBackdrop.qml Switcher.qml
                 SwitcherPanel.qml ControlCentre.qml ControlCentrePanel.qml CentreButton.qml CentreIcon.qml CentreLevel.qml CentreSurface.qml
                 SoundList.qml Banners.qml
                 BannerCard.qml BannerStack.qml NotificationCentre.qml NotificationList.qml PasswordPrompt.qml PasswordPanel.qml KeyringScreen.qml KeyringPanel.qml LinkButton.qml PasswordField.qml
                 PasscodePane.qml WaitPane.qml
                 ScreensChoices.qml ScreensQuestion.qml MirrorRoom.qml PowerChoices.qml PowerQuestion.qml PowerScreen.qml RestCover.qml RestBlack.qml
                 KeyboardHide.qml KeyboardHideButton.qml ScreensPicture.qml)
        add_test(NAME "qmllint-${file}"
            COMMAND Qt6::qmllint --max-warnings 0 -I "${QT_QML_OUTPUT_DIRECTORY}" -I "${MFRUITOS_QML_IMPORT_PATH}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
    endforeach()
    add_test(NAME qmllint-ShellWindow.qml
        COMMAND Qt6::qmllint --max-warnings 0 --unresolved-type disable --missing-property disable
                --unqualified disable -I "${QT_QML_OUTPUT_DIRECTORY}" -I "${MFRUITOS_QML_IMPORT_PATH}"
                "${CMAKE_CURRENT_SOURCE_DIR}/ShellWindow.qml")

    # The home screen and search driven with the mouse and the keyboard
    # (Qt Quick Test, off screen): tests/qml/tst_*.qml.
    if(BUILD_TESTING)
        find_package(Qt6 6.8 REQUIRED COMPONENTS Gui QuickTest)
        qt_add_executable(tst_qml tests/tst_qml.cpp)
        target_link_libraries(tst_qml PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::QuickTest)
        target_compile_definitions(tst_qml PRIVATE
            QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml" TEST_SCHEMAS="${test_schemas}")
        add_dependencies(tst_qml mfruitshell test-schemas)
        add_test(NAME qml COMMAND tst_qml)
        set_tests_properties(qml PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${QT_QML_OUTPUT_DIRECTORY}:${MFRUITOS_QML_IMPORT_PATH}")
    endif()
endif()
