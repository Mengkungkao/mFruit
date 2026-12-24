cmake_minimum_required(VERSION 3.25)
# The version is the package's (debian/changelog); tests/test_core.py checks
# that they agree.
project(mfruitos-core VERSION 0.1 LANGUAGES C)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0>=2.80 gio-unix-2.0)
pkg_get_variable(GLIB_COMPILE_RESOURCES gio-2.0 glib_compile_resources)
if(NOT GLIB_COMPILE_RESOURCES)
    find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The D-Bus interfaces: platform/dbus/ beside this folder (dbus/ beside
# core/ in the source package). They are compiled in.
set(DBUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../dbus" CACHE PATH "The folder of the D-Bus interface files")
set(INTERFACES "${DBUS_DIR}/org.mfruitos.Core1.Apps.xml" "${DBUS_DIR}/org.mfruitos.Core1.Settings.xml")
add_custom_command(
    OUTPUT resources.c resources.h
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${DBUS_DIR} --c-name=core --generate-source
            --target=resources.c ${CMAKE_CURRENT_SOURCE_DIR}/src/core.gresource.xml
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${DBUS_DIR} --c-name=core --generate-header
            --target=resources.h ${CMAKE_CURRENT_SOURCE_DIR}/src/core.gresource.xml
    DEPENDS src/core.gresource.xml ${INTERFACES}
    COMMENT "Compiling the D-Bus interface files in")

add_library(core STATIC
    src/desktop.c src/desktop.h
    src/units.c src/units.h
    src/settings.c src/settings.h
    src/launcher.c src/launcher.h
    src/service.c src/service.h
    ${CMAKE_CURRENT_BINARY_DIR}/resources.c ${CMAKE_CURRENT_BINARY_DIR}/resources.h)
target_include_directories(core PUBLIC src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(core PUBLIC PkgConfig::GIO)
target_compile_definitions(core PUBLIC G_LOG_DOMAIN="mfruitos-core"
    GLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_80 GLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_80)
target_compile_options(core PUBLIC -Wall -Wextra -Wno-unused-parameter -Wshadow -Wstrict-prototypes)

add_executable(mfruitos-core src/main.c)
target_link_libraries(mfruitos-core PRIVATE core)
target_compile_definitions(mfruitos-core PRIVATE CORE_VERSION="${PROJECT_VERSION}")

install(TARGETS mfruitos-core RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES ${INTERFACES} DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)
install(FILES org.mfruitos.Core1.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES mfruitos-core.service DESTINATION lib/systemd/user)

option(BUILD_TESTING "Build the unit tests" ON)
if(BUILD_TESTING)
    enable_testing()
    foreach(name desktop units settings service)
        add_executable(test-${name} tests/test-${name}.c)
        target_link_libraries(test-${name} PRIVATE core)
        add_test(NAME ${name} COMMAND test-${name})
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8")
    endforeach()
    target_compile_definitions(test-service PRIVATE DBUS_DIR="${DBUS_DIR}")
endif()
