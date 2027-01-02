cmake_minimum_required(VERSION 3.25)
# The version is the package's (debian/changelog); tests/test_system.py
# checks that they agree.
project(mfruitos-system VERSION 0.22 LANGUAGES C)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0>=2.80 gio-unix-2.0)
# Hashes: libcrypt-dev, which every C compiler brings on Debian.
pkg_check_modules(CRYPT REQUIRED IMPORTED_TARGET libcrypt)
# The key of the saved passwords (src/keys.h).
pkg_check_modules(GCRYPT REQUIRED IMPORTED_TARGET libgcrypt)
pkg_get_variable(GLIB_COMPILE_RESOURCES gio-2.0 glib_compile_resources)
if(NOT GLIB_COMPILE_RESOURCES)
    find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The D-Bus interfaces: platform/dbus/ beside this folder (dbus/ beside
# system/ in the source package). They are compiled in.
set(DBUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../dbus" CACHE PATH "The folder of the D-Bus interface files")
set(INTERFACES "${DBUS_DIR}/org.mfruitos.System1.Settings.xml" "${DBUS_DIR}/org.mfruitos.System1.Power.xml"
    "${DBUS_DIR}/org.mfruitos.System1.Storage.xml" "${DBUS_DIR}/org.mfruitos.System1.Passcode.xml"
    "${DBUS_DIR}/org.mfruitos.System1.People.xml"
    "${DBUS_DIR}/org.mfruitos.Light1.Warnings.xml")
add_custom_command(
    OUTPUT resources.c resources.h
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${DBUS_DIR} --c-name=system --generate-source
            --target=resources.c ${CMAKE_CURRENT_SOURCE_DIR}/src/system.gresource.xml
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${DBUS_DIR} --c-name=system --generate-header
            --target=resources.h ${CMAKE_CURRENT_SOURCE_DIR}/src/system.gresource.xml
    DEPENDS src/system.gresource.xml ${INTERFACES}
    COMMENT "Compiling the D-Bus interface files in")

add_library(system STATIC
    src/config.c src/config.h
    src/raspi.c src/raspi.h
    src/timezone.c src/timezone.h
    src/clock.c src/clock.h
    src/boot.c src/boot.h
    src/panel.c src/panel.h
    src/keyboard.c src/keyboard.h
    src/firmware.c src/firmware.h
    src/packages.c src/packages.h
    src/passcode.c src/passcode.h
    src/people.c src/people.h
    src/tries.c src/tries.h
    src/keys.c src/keys.h
    src/keyring.c src/keyring.h
    src/settings.c src/settings.h
    src/restart.c src/restart.h
    src/authority.c src/authority.h
    src/service.c src/service.h
    src/light.c src/light.h
    src/guard.c src/guard.h
    ${CMAKE_CURRENT_BINARY_DIR}/resources.c ${CMAKE_CURRENT_BINARY_DIR}/resources.h)
target_include_directories(system PUBLIC src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(system PUBLIC PkgConfig::GIO PkgConfig::CRYPT PkgConfig::GCRYPT)
target_compile_definitions(system PUBLIC G_LOG_DOMAIN="mfruitos-system"
    GLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_80 GLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_80)
target_compile_options(system PUBLIC -Wall -Wextra -Wno-unused-parameter -Wshadow -Wstrict-prototypes)

add_executable(mfruitos-system src/main.c)
target_link_libraries(mfruitos-system PRIVATE system)
target_compile_definitions(mfruitos-system PRIVATE SYSTEM_VERSION="${PROJECT_VERSION}")

# A person's passcode, for PAM at the login screen.
add_executable(mfruitos-passcode src/passcode_main.c)
target_link_libraries(mfruitos-passcode PRIVATE system)
target_compile_definitions(mfruitos-passcode PRIVATE SYSTEM_VERSION="${PROJECT_VERSION}")

# The Wi-Fi connection, kept: plain C, with nothing of GLib's.
add_library(wifi STATIC src/wifi.c src/wifi.h)
target_include_directories(wifi PUBLIC src)
target_compile_definitions(wifi PRIVATE _GNU_SOURCE)
target_compile_options(wifi PUBLIC -Wall -Wextra -Wshadow -Wstrict-prototypes)
add_executable(mfruitos-wifi-keepalive src/keepalive.c)
target_link_libraries(mfruitos-wifi-keepalive PRIVATE wifi)
target_compile_definitions(mfruitos-wifi-keepalive PRIVATE _GNU_SOURCE SYSTEM_VERSION="${PROJECT_VERSION}")

# A screen that came back without a word, set up again: plain C too.
add_library(screens STATIC src/screens.c src/screens.h)
target_include_directories(screens PUBLIC src)
target_compile_definitions(screens PRIVATE _GNU_SOURCE)
target_compile_options(screens PUBLIC -Wall -Wextra -Wshadow -Wstrict-prototypes)
add_executable(mfruitos-screens src/screens_main.c)
target_link_libraries(mfruitos-screens PRIVATE screens)
target_compile_definitions(mfruitos-screens PRIVATE _GNU_SOURCE SYSTEM_VERSION="${PROJECT_VERSION}")

# What the light of the Whisplay HAT Plus shows.
add_executable(mfruitos-light src/light_main.c)
target_link_libraries(mfruitos-light PRIVATE system)
target_compile_definitions(mfruitos-light PRIVATE SYSTEM_VERSION="${PROJECT_VERSION}")

install(TARGETS mfruitos-system mfruitos-passcode mfruitos-wifi-keepalive mfruitos-screens mfruitos-light RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES ${INTERFACES} DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)
install(FILES org.mfruitos.System1.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system-services)
install(FILES org.mfruitos.System1.conf org.mfruitos.Light1.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)
# Read after PackageKit's own rules in /usr/share; the file says why.
install(FILES mfruitos-packagekit.conf DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/dbus-1/system.d)
install(FILES mfruitos-system.service mfruitos-wifi-keepalive.service mfruitos-screens.service
    mfruitos-light.service mfruitos-waits.service mfruitos-waits.path
    DESTINATION lib/systemd/system)
install(FILES 60-mfruitos-screens.rules 70-mfruitos-whisplay.rules DESTINATION lib/udev/rules.d)
install(FILES org.mfruitos.system1.policy org.mfruitos.light1.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
install(FILES org.mfruitos.system1.rules org.mfruitos.packages.rules
    DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/rules.d)

option(BUILD_TESTING "Build the unit tests" ON)
if(BUILD_TESTING)
    enable_testing()
    foreach(name raspi settings timezone clock boot panel keyboard firmware packages passcode tries keys keyring people restart service wifi screens light guard)
        add_executable(test-${name} tests/test-${name}.c)
        target_link_libraries(test-${name} PRIVATE system wifi screens)
        add_test(NAME ${name} COMMAND test-${name})
        target_compile_definitions(test-${name} PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
            DBUS_DIR="${DBUS_DIR}")
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8")
    endforeach()
endif()
