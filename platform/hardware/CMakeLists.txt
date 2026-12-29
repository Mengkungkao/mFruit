cmake_minimum_required(VERSION 3.25)
# The version is the package's (debian/changelog); tests/test_hardware.py
# checks that they agree.
project(mfruitos-hardware VERSION 0.1 LANGUAGES C)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0>=2.80 gio-unix-2.0)
pkg_check_modules(GUDEV REQUIRED IMPORTED_TARGET gudev-1.0)
pkg_get_variable(GLIB_COMPILE_RESOURCES gio-2.0 glib_compile_resources)
if(NOT GLIB_COMPILE_RESOURCES)
    find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The D-Bus interfaces: platform/dbus/ beside this folder (dbus/ beside
# hardware/ in the source package). They are compiled in.
set(DBUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../dbus" CACHE PATH "The folder of the D-Bus interface files")
# The facts about boards: hardware/ in the repository (facts/ beside
# hardware/ in the source package). They are installed beside the program.
set(FACTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../hardware" CACHE PATH "The folder of the facts about boards")
set(FACTS_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/mfruitos/hardware")

set(INTERFACES "${DBUS_DIR}/org.mfruitos.Hardware1.Board.xml" "${DBUS_DIR}/org.mfruitos.Hardware1.Serial.xml")
add_custom_command(
    OUTPUT resources.c resources.h
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${DBUS_DIR} --c-name=hardware --generate-source
            --target=resources.c ${CMAKE_CURRENT_SOURCE_DIR}/src/hardware.gresource.xml
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${DBUS_DIR} --c-name=hardware --generate-header
            --target=resources.h ${CMAKE_CURRENT_SOURCE_DIR}/src/hardware.gresource.xml
    DEPENDS src/hardware.gresource.xml ${INTERFACES}
    COMMENT "Compiling the D-Bus interface files in")

add_library(hardware STATIC
    src/announce.c src/announce.h
    src/board.c src/board.h
    src/serial.c src/serial.h
    src/service.c src/service.h
    ${CMAKE_CURRENT_BINARY_DIR}/resources.c ${CMAKE_CURRENT_BINARY_DIR}/resources.h)
target_include_directories(hardware PUBLIC src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(hardware PUBLIC PkgConfig::GIO PkgConfig::GUDEV)
target_compile_definitions(hardware PUBLIC G_LOG_DOMAIN="mfruitos-hardware"
    GLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_80 GLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_80)
target_compile_options(hardware PUBLIC -Wall -Wextra -Wno-unused-parameter -Wshadow -Wstrict-prototypes)

add_executable(mfruitos-hardware src/main.c)
target_link_libraries(mfruitos-hardware PRIVATE hardware)
target_compile_definitions(mfruitos-hardware PRIVATE HARDWARE_VERSION="${PROJECT_VERSION}"
    HARDWARE_FACTS="${CMAKE_INSTALL_PREFIX}/${FACTS_INSTALL_DIR}")

install(TARGETS mfruitos-hardware RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES ${INTERFACES} DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)
install(FILES org.mfruitos.Hardware1.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES mfruitos-hardware.service DESTINATION lib/systemd/user)
install(DIRECTORY ${FACTS_DIR}/profiles DESTINATION ${FACTS_INSTALL_DIR} FILES_MATCHING PATTERN "board.conf")
install(FILES ${FACTS_DIR}/usb-serial.conf ${FACTS_DIR}/board.svg DESTINATION ${FACTS_INSTALL_DIR})

option(BUILD_TESTING "Build the unit tests" ON)
if(BUILD_TESTING)
    enable_testing()
    foreach(name board serial)
        add_executable(test-${name} tests/test-${name}.c)
        target_link_libraries(test-${name} PRIVATE hardware)
        add_test(NAME ${name} COMMAND test-${name})
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8")
    endforeach()
endif()
