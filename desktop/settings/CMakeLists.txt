# mfruitos-settings: mfruit-settings, the mFruit OS Settings app. A C++
# program; its views are the QML module MFruit.Settings, which the build
# links into it, with the pages it lists (pages.json). Needs Qt 6.8, as Debian
# Trixie ships it, and the MFruit QML module (mfruitos-theme) at run time.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-settings VERSION 0.48 LANGUAGES C CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Qml Quick WaylandClient)
# The sound server's client library, for the Sound page.
find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
# GSettings, for the Appearance page.
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0 gio-unix-2.0)
# The keyboards and touch screens connected, for choosing a passcode.
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
# Which keyboard layouts can type Latin letters.
pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
# The compositor's, for the Display page, and its scanner, which makes C code
# of a protocol.
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
qt_standard_project_setup(REQUIRES 6.8)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# The build tree holds the module's qmldir and types, for qmllint and the
# QML tests.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Where qmllint finds the QML modules Settings imports that are not Qt's: the
# directory that holds MFruit/ (desktop/themes in this repository). With it
# set, `ctest` lints every QML file, fails on any warning, and runs the QML
# tests.
set(MFRUITOS_QML_IMPORT_PATH "" CACHE PATH "Directory that holds the MFruit QML module, for qmllint and tests")

# What Settings shares with the shell and mFruit Store (desktop/common).
set(common_dir "${CMAKE_CURRENT_SOURCE_DIR}/../common")

set(settings_sources
    src/logging.h src/logging.cpp
    src/catalog.h src/catalog.cpp
    src/search.h src/search.cpp
    src/navigator.h src/navigator.cpp
    src/settingswindow.h src/settingswindow.cpp
    src/keyboardwatch.h src/keyboardwatch.cpp
    src/wifilogic.h src/wifilogic.cpp
    src/wifi.h src/wifi.cpp
    src/countries.h src/countries.cpp
    src/countrylist.h src/countrylist.cpp
    src/systemsettings.h src/systemsettings.cpp
    src/passcodesettings.h src/passcodesettings.cpp
    src/passwordchange.h src/passwordchange.cpp
    src/users.h src/users.cpp
    src/bluetoothlogic.h src/bluetoothlogic.cpp
    src/rfkill.h src/rfkill.cpp
    src/bluetoothagent.h src/bluetoothagent.cpp
    src/bluetooth.h src/bluetooth.cpp
    src/sound.h src/sound.cpp
    src/displaysettings.h src/displaysettings.cpp
    src/ownpicture.h src/ownpicture.cpp
    src/picturefolder.h src/picturefolder.cpp
    src/appearancesettings.h src/appearancesettings.cpp
    src/timezones.h src/timezones.cpp
    src/clockstate.h src/clockstate.cpp
    src/computerlogic.h src/computerlogic.cpp
    src/computerinfo.h src/computerinfo.cpp
    src/storagelogic.h src/storagelogic.cpp
    src/storage.h src/storage.cpp
    src/drives.h src/drives.cpp
    src/applauncher.h src/applauncher.cpp
    src/screenkeyboard.h src/screenkeyboard.cpp
    "${common_dir}/gnomesettings.h" "${common_dir}/gnomesettings.cpp"
    "${common_dir}/desktoplook.h" "${common_dir}/desktoplook.cpp"
    "${common_dir}/accesschoices.h" "${common_dir}/accesschoices.cpp"
    "${common_dir}/inputchoices.h" "${common_dir}/inputchoices.cpp"
    "${common_dir}/notificationchoices.h" "${common_dir}/notificationchoices.cpp"
    "${common_dir}/deskchoices.h" "${common_dir}/deskchoices.cpp"
    src/deskshell.h src/deskshell.cpp
    src/person.h
    "${common_dir}/keyboardlayouts.h" "${common_dir}/keyboardlayouts.cpp"
    src/notificationapps.h src/notificationapps.cpp
    src/startupapps.h src/startupapps.cpp
    src/defaultapps.h src/defaultapps.cpp
    "${common_dir}/iconprovider.h" "${common_dir}/iconprovider.cpp"
    "${common_dir}/icontile.h" "${common_dir}/icontile.cpp"
    "${common_dir}/restchoices.h" "${common_dir}/restchoices.cpp"
    "${common_dir}/lockchoices.h" "${common_dir}/lockchoices.cpp"
    "${common_dir}/account.h" "${common_dir}/account.cpp"
    "${common_dir}/keyboarddevices.h" "${common_dir}/keyboarddevices.cpp"
    "${common_dir}/keyboards.h"
    "${common_dir}/personname.h" "${common_dir}/personname.cpp"
    "${common_dir}/personpicture.h" "${common_dir}/personpicture.cpp"
    "${common_dir}/trywait.h" "${common_dir}/trywait.cpp"
    "${common_dir}/wallclock.h" "${common_dir}/wallclock.cpp"
    "${common_dir}/windowseen.h" "${common_dir}/windowseen.cpp"
    "${common_dir}/searchtext.h" "${common_dir}/searchtext.cpp"
    "${common_dir}/soundlogic.h" "${common_dir}/soundlogic.cpp"
    "${common_dir}/soundserver.h" "${common_dir}/soundserver.cpp"
    "${common_dir}/displaylogic.h" "${common_dir}/displaylogic.cpp"
    "${common_dir}/displayserver.h" "${common_dir}/displayserver.cpp"
    "${common_dir}/onewindow.h" "${common_dir}/onewindow.cpp"
    "${common_dir}/packagelogic.h" "${common_dir}/packagelogic.cpp"
    "${common_dir}/packagekit.h" "${common_dir}/packagekit.cpp"
    "${common_dir}/polkitask.h" "${common_dir}/polkitask.cpp"
    "${common_dir}/updatelogic.h" "${common_dir}/updatelogic.cpp"
    "${common_dir}/softwareupdates.h" "${common_dir}/softwareupdates.cpp"
)
set(settings_qml
    qml/Main.qml
    qml/SettingsView.qml
    qml/RootPage.qml
    qml/SidebarRow.qml
    qml/AccountHeader.qml
    qml/DetailPage.qml
    qml/AboutPage.qml
    qml/GeneralPage.qml
    qml/StoragePage.qml
    qml/SpaceRow.qml
    qml/ActionRow.qml
    qml/WifiPage.qml
    qml/NetworkRow.qml
    qml/EntryField.qml
    qml/FieldsForm.qml
    qml/BluetoothPage.qml
    qml/DeviceRow.qml
    qml/SoundPage.qml
    qml/SliderRow.qml
    qml/StepRow.qml
    qml/KeyboardPage.qml
    qml/NotificationsPage.qml
    qml/DesktopDockPage.qml
    qml/DisplayPage.qml
    qml/ScreenLayout.qml
    qml/ChoiceSheet.qml
    qml/AccessibilityPage.qml
    qml/LockScreenPage.qml
    qml/PasscodeSheet.qml
    qml/UsersPage.qml
    qml/StartupAppsPage.qml
    qml/DefaultAppsPage.qml
    qml/AddUserSheet.qml
    "${common_dir}/qml/login/Avatar.qml"
    qml/LockGate.qml
    "${common_dir}/qml/login/PasscodePane.qml"
    "${common_dir}/qml/login/PasswordField.qml"
    "${common_dir}/qml/login/WaitPane.qml"
    "${common_dir}/qml/login/LinkButton.qml"
    qml/AppearancePage.qml
    qml/ChoiceGrid.qml
    qml/ChoiceTile.qml
    qml/DesktopPreview.qml
    qml/PictureChooser.qml
    qml/DateTimePage.qml
    qml/NumberColumn.qml
    qml/RaspberryPiPage.qml
    qml/RestartBar.qml
    qml/SoftwareUpdatePage.qml
    qml/InfoButton.qml
    "${common_dir}/qml/BackSwipe.qml"
    "${common_dir}/qml/InfoRow.qml"
    "${common_dir}/qml/NavigationBar.qml"
    "${common_dir}/qml/ProgressRow.qml"
    "${common_dir}/qml/ScreensPicture.qml"
    "${common_dir}/qml/StackPage.qml"
)
# The QML files sit at the module's top, not in qml/.
foreach(file ${settings_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
# qmllint 6.8.2 crashes on any .js file with --max-warnings, as the test has it.
set_source_files_properties("${common_dir}/qml/typing.js" PROPERTIES
    QT_RESOURCE_ALIAS typing.js QT_QML_SKIP_QMLLINT TRUE)
set_source_files_properties(pages.json PROPERTIES QT_RESOURCE_ALIAS pages.json)

# outputprotocol: wlr-output-management, for the Display page.
include("${common_dir}/outputprotocol.cmake")
# typingrule.h: the on-screen keyboard only for a text field. The shell has
# its test.
include("${common_dir}/typingrule.cmake")

# The module, as a static library that the program and the tests link.
qt_add_library(mfruitsettings STATIC)
qt_add_qml_module(mfruitsettings
    URI MFruit.Settings
    VERSION 1.0
    SOURCES ${settings_sources}
    QML_FILES ${settings_qml} "${common_dir}/qml/typing.js"
    RESOURCES pages.json
    # SettingsSearch is a QAbstractListModel, which QtQml.Models describes.
    DEPENDENCIES
        QtQml.Models
        QtQuick
    IMPORT_PATH
        ${MFRUITOS_QML_IMPORT_PATH}
)
target_include_directories(mfruitsettings PUBLIC src "${common_dir}")
# What the shared sources log to.
target_compile_definitions(mfruitsettings PRIVATE MFRUIT_LOG_CATEGORY="mfruit.settings")
target_compile_options(mfruitsettings PRIVATE -Wall -Wextra)
target_compile_definitions(mfruitsettings PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)
target_link_libraries(mfruitsettings PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick
    PRIVATE PkgConfig::PULSE PkgConfig::GIO PkgConfig::UDEV PkgConfig::XKBCOMMON outputprotocol)
typing_rule(mfruitsettings)

qt_add_executable(mfruit-settings src/main.cpp)
target_compile_options(mfruit-settings PRIVATE -Wall -Wextra)
target_compile_definitions(mfruit-settings PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING
    MFRUITOS_SETTINGS_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruit-settings PRIVATE mfruitsettings mfruitsettingsplugin Qt6::Gui Qt6::Qml)

install(TARGETS mfruit-settings RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES org.mfruitos.Settings.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES org.mfruitos.Settings.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
install(FILES mfruit-settings.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    # What the tests share with the shell's and mFruit Store's.
    include_directories("${common_dir}/tests")
    # The catalog, search and the navigator, in C++.
    qt_add_executable(tst_settings tests/tst_settings.cpp)
    target_link_libraries(tst_settings PRIVATE mfruitsettings Qt6::Test)
    target_compile_definitions(tst_settings PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME settings COMMAND tst_settings)

    # The window's size on each screen.
    qt_add_executable(tst_window tests/tst_window.cpp)
    target_link_libraries(tst_window PRIVATE mfruitsettings Qt6::Gui Qt6::Test)
    add_test(NAME window COMMAND tst_window)
    set_tests_properties(window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The Wi-Fi page's own decisions, the countries and the networks model.
    qt_add_executable(tst_wifilogic tests/tst_wifilogic.cpp)
    target_link_libraries(tst_wifilogic PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME wifilogic COMMAND tst_wifilogic)
    set_tests_properties(settings PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # Wi-Fi and mfruitos-system's settings against stand-ins on a private
    # bus (python3-dbusmock); skipped without them.
    qt_add_executable(tst_wifi tests/tst_wifi.cpp tests/mockbus.h tests/mockbus.cpp)
    target_include_directories(tst_wifi PRIVATE tests)
    target_link_libraries(tst_wifi PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME wifi COMMAND tst_wifi)
    # Whether the on-screen keyboard shows, from a stand-in on the same bus.
    qt_add_executable(tst_keyboardwatch tests/tst_keyboardwatch.cpp tests/mockbus.h tests/mockbus.cpp)
    target_include_directories(tst_keyboardwatch PRIVATE tests)
    target_link_libraries(tst_keyboardwatch PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME keyboardwatch COMMAND tst_keyboardwatch)
    # The Bluetooth page's own decisions.
    qt_add_executable(tst_bluetoothlogic tests/tst_bluetoothlogic.cpp)
    target_link_libraries(tst_bluetoothlogic PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME bluetoothlogic COMMAND tst_bluetoothlogic)
    # Bluetooth and its pairing agent against a stand-in for BlueZ on the
    # same private bus; skipped without it.
    qt_add_executable(tst_bluetooth tests/tst_bluetooth.cpp tests/mockbus.h tests/mockbus.cpp
        tests/mockbluez.h tests/mockbluez.cpp)
    target_include_directories(tst_bluetooth PRIVATE tests)
    target_link_libraries(tst_bluetooth PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME bluetooth COMMAND tst_bluetooth)
    # The Sound page's own decisions.
    qt_add_executable(tst_soundlogic tests/tst_soundlogic.cpp)
    target_link_libraries(tst_soundlogic PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME soundlogic COMMAND tst_soundlogic)
    # The sound against a PulseAudio of the test's own; skipped without it.
    set(mock_sound "${common_dir}/tests/mocksound.h" "${common_dir}/tests/mocksound.cpp")
    qt_add_executable(tst_sound tests/tst_sound.cpp ${mock_sound})
    target_include_directories(tst_sound PRIVATE tests)
    target_link_libraries(tst_sound PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME sound COMMAND tst_sound)
    # The Display page's own decisions.
    qt_add_executable(tst_displaylogic tests/tst_displaylogic.cpp)
    target_link_libraries(tst_displaylogic PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME displaylogic COMMAND tst_displaylogic)
    # The screens against a compositor of the test's own, and kanshi, which
    # puts them back at login; that part is skipped without it.
    pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
    set(mock_screens "${common_dir}/tests/mockscreens.h" "${common_dir}/tests/mockscreens.cpp")
    qt_add_executable(tst_display tests/tst_display.cpp ${mock_screens})
    target_include_directories(tst_display PRIVATE tests)
    target_link_libraries(tst_display PRIVATE mfruitsettings outputprotocol PkgConfig::WAYLAND_SERVER Qt6::DBus
        Qt6::Test)
    add_test(NAME display COMMAND tst_display)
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
    # How the desktop looks, in those settings, and the copy of a picture.
    qt_add_executable(tst_appearance tests/tst_appearance.cpp tests/mocklook.h tests/mocklook.cpp)
    target_include_directories(tst_appearance PRIVATE tests)
    target_compile_definitions(tst_appearance PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_appearance PRIVATE mfruitsettings PkgConfig::GIO Qt6::Gui Qt6::Test)
    add_dependencies(tst_appearance test-schemas)
    add_test(NAME appearance COMMAND tst_appearance)
    set_tests_properties(appearance PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # What the person chose on the Accessibility page, in those settings.
    qt_add_executable(tst_accessibility tests/tst_accessibility.cpp)
    target_compile_definitions(tst_accessibility PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_accessibility PRIVATE mfruitsettings PkgConfig::GIO Qt6::Test)
    add_dependencies(tst_accessibility test-schemas)
    add_test(NAME accessibility COMMAND tst_accessibility)
    # What the person chose for the mouse and the keyboard, in those
    # settings, and the keyboard layouts.
    qt_add_executable(tst_inputs tests/tst_inputs.cpp)
    target_compile_definitions(tst_inputs PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_inputs PRIVATE mfruitsettings PkgConfig::GIO Qt6::Test)
    add_dependencies(tst_inputs test-schemas)
    add_test(NAME inputs COMMAND tst_inputs)
    # What the person chose for notifications.
    qt_add_executable(tst_notificationchoices tests/tst_notificationchoices.cpp)
    target_compile_definitions(tst_notificationchoices PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_notificationchoices PRIVATE mfruitsettings PkgConfig::GIO Qt6::Test)
    add_dependencies(tst_notificationchoices test-schemas)
    add_test(NAME notificationchoices COMMAND tst_notificationchoices)
    # The apps that sent one, and one to try, on a bus of the test's own.
    qt_add_executable(tst_notificationapps tests/tst_notificationapps.cpp
        "${common_dir}/tests/testbus.h" "${common_dir}/tests/testbus.cpp")
    target_include_directories(tst_notificationapps PRIVATE "${common_dir}/tests")
    target_compile_definitions(tst_notificationapps PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_notificationapps PRIVATE mfruitsettings PkgConfig::GIO Qt6::DBus Qt6::Test)
    add_dependencies(tst_notificationapps test-schemas)
    add_test(NAME notificationapps COMMAND tst_notificationapps)
    # The apps that open at login, with files of the test's own.
    qt_add_executable(tst_startupapps tests/tst_startupapps.cpp)
    target_link_libraries(tst_startupapps PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME startupapps COMMAND tst_startupapps)
    # The apps that open links and files, with files of the test's own.
    qt_add_executable(tst_defaultapps tests/tst_defaultapps.cpp)
    target_link_libraries(tst_defaultapps PRIVATE mfruitsettings PkgConfig::GIO Qt6::Test)
    add_test(NAME defaultapps COMMAND tst_defaultapps)
    # What the person chose for the dock, the home screen and the windows.
    qt_add_executable(tst_deskchoices tests/tst_deskchoices.cpp)
    target_compile_definitions(tst_deskchoices PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_deskchoices PRIVATE mfruitsettings PkgConfig::GIO Qt6::Test)
    add_dependencies(tst_deskchoices test-schemas)
    add_test(NAME deskchoices COMMAND tst_deskchoices)
    # Asking the shell, on a bus of the test's own.
    qt_add_executable(tst_deskshell tests/tst_deskshell.cpp
        "${common_dir}/tests/testbus.h" "${common_dir}/tests/testbus.cpp")
    target_include_directories(tst_deskshell PRIVATE "${common_dir}/tests")
    target_link_libraries(tst_deskshell PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME deskshell COMMAND tst_deskshell)
    # Whether a window can be seen.
    qt_add_executable(tst_windowseen tests/tst_windowseen.cpp)
    target_link_libraries(tst_windowseen PRIVATE mfruitsettings Qt6::Quick Qt6::Test)
    add_test(NAME windowseen COMMAND tst_windowseen)
    set_tests_properties(windowseen PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    # The clock that the shell and Settings show.
    qt_add_executable(tst_clock tests/tst_clock.cpp)
    target_compile_definitions(tst_clock PRIVATE TEST_SCHEMAS="${test_schemas}")
    target_link_libraries(tst_clock PRIVATE mfruitsettings Qt6::Test)
    add_dependencies(tst_clock test-schemas)
    add_test(NAME clock COMMAND tst_clock)
    # The Date & Time page's own decisions, and the clock against a stand-in
    # for mfruitos-system; that part is skipped without python3-dbusmock.
    qt_add_executable(tst_datetime tests/tst_datetime.cpp tests/mockbus.h tests/mockbus.cpp)
    target_include_directories(tst_datetime PRIVATE tests)
    target_link_libraries(tst_datetime PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME datetime COMMAND tst_datetime)
    # The Software Update page's own decisions.
    qt_add_executable(tst_updatelogic tests/tst_updatelogic.cpp)
    target_link_libraries(tst_updatelogic PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME updatelogic COMMAND tst_updatelogic)
    # Finding and installing updates against a stand-in for PackageKit;
    # skipped without python3-dbusmock.
    set(mock_packagekit tests/mockpackagekit.h tests/mockpackagekit.cpp
        "${common_dir}/tests/mocktransactions.h" "${common_dir}/tests/mocktransactions.cpp")
    qt_add_executable(tst_updates tests/tst_updates.cpp tests/mockbus.h tests/mockbus.cpp ${mock_packagekit})
    target_include_directories(tst_updates PRIVATE tests "${common_dir}/tests")
    target_link_libraries(tst_updates PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME updates COMMAND tst_updates)
    # What the Storage page counts, and the Bin emptied, in the test's own
    # folders.
    qt_add_executable(tst_storagelogic tests/tst_storagelogic.cpp)
    target_link_libraries(tst_storagelogic PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME storagelogic COMMAND tst_storagelogic)
    # The same against folders and a dpkg-query of the test's own, the USB
    # drives against a stand-in for UDisks, and opening apps against one for
    # mfruitos-core; the last two are skipped without python3-dbusmock.
    set(mock_storage tests/mockplaces.h tests/mockplaces.cpp tests/mockudisks.h tests/mockudisks.cpp)
    qt_add_executable(tst_storage tests/tst_storage.cpp tests/mockbus.h tests/mockbus.cpp ${mock_storage})
    target_include_directories(tst_storage PRIVATE tests)
    target_link_libraries(tst_storage PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME storage COMMAND tst_storage)
    # What the About page says, of a computer whose files are the test's own.
    qt_add_executable(tst_computer tests/tst_computer.cpp tests/mockcomputer.h)
    target_include_directories(tst_computer PRIVATE tests)
    target_link_libraries(tst_computer PRIVATE mfruitsettings Qt6::Test)
    add_test(NAME computer COMMAND tst_computer)
    # The people, against stand-ins for mfruitos-system, AccountsService and
    # passwd; skipped without python3-dbusmock.
    set(mock_people tests/mockpeople.h tests/mockpeople.cpp)
    qt_add_executable(tst_users tests/tst_users.cpp tests/mockbus.h tests/mockbus.cpp ${mock_people})
    target_include_directories(tst_users PRIVATE tests)
    target_link_libraries(tst_users PRIVATE mfruitsettings Qt6::DBus Qt6::Test)
    add_test(NAME users COMMAND tst_users)
    set_tests_properties(users PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # What waits for a restart, restarting, and what the firmware says about
    # power and heat, against the same stand-in; skipped without it.
    qt_add_executable(tst_system tests/tst_system.cpp tests/mockbus.h tests/mockbus.cpp ${mock_screens})
    target_include_directories(tst_system PRIVATE tests)
    target_link_libraries(tst_system PRIVATE mfruitsettings outputprotocol PkgConfig::WAYLAND_SERVER Qt6::DBus Qt6::Test)
    add_test(NAME system COMMAND tst_system)
    # The program's command line. --list needs no screen, whatever
    # QT_QPA_PLATFORM says.
    add_test(NAME list COMMAND mfruit-settings --list)
    set_tests_properties(list PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;DISPLAY=:99"
        PASS_REGULAR_EXPRESSION "raspberry-pi/i2c\tI2C")
    add_test(NAME unknown-page COMMAND mfruit-settings no-such-page)
    set_tests_properties(unknown-page PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" WILL_FAIL TRUE)
endif()

if(MFRUITOS_QML_IMPORT_PATH)
    enable_testing()
    add_test(NAME qmllint
        COMMAND Qt6::qmllint --max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitsettings.rsp")

    # The program started more than once, on a session bus of the test's own;
    # skipped without dbus-daemon.
    if(BUILD_TESTING)
        qt_add_executable(tst_onewindow tests/tst_onewindow.cpp)
        add_dependencies(tst_onewindow mfruit-settings)
        target_link_libraries(tst_onewindow PRIVATE Qt6::Core Qt6::DBus Qt6::Test)
        target_compile_definitions(tst_onewindow PRIVATE SETTINGS_PROGRAM="$<TARGET_FILE:mfruit-settings>")
        add_test(NAME onewindow COMMAND tst_onewindow)
        set_tests_properties(onewindow PROPERTIES ENVIRONMENT "QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")
    endif()

    # The window driven with the keyboard and the mouse, off screen
    # (Qt Quick Test): tests/qml/tst_*.qml.
    if(BUILD_TESTING)
        find_package(Qt6 6.8 REQUIRED COMPONENTS QuickTest)
        qt_add_executable(tst_qml tests/tst_qml.cpp tests/mockbus.h tests/mockbus.cpp
            tests/mockbluez.h tests/mockbluez.cpp ${mock_sound}
            ${mock_screens} tests/mocklook.h tests/mocklook.cpp
            tests/mockcomputer.h ${mock_packagekit} ${mock_storage} ${mock_people})
        target_include_directories(tst_qml PRIVATE tests "${common_dir}/tests")
        add_dependencies(tst_qml test-schemas)
        target_link_libraries(tst_qml PRIVATE mfruitsettings mfruitsettingsplugin outputprotocol
            PkgConfig::WAYLAND_SERVER PkgConfig::GIO Qt6::Core Qt6::DBus Qt6::Qml Qt6::QuickTest)
        target_compile_definitions(tst_qml PRIVATE
            QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml" TEST_SCHEMAS="${test_schemas}")
        add_test(NAME qml COMMAND tst_qml)
        set_tests_properties(qml PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${MFRUITOS_QML_IMPORT_PATH}")
    endif()
endif()
