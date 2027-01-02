# mfruitos-browser: mfruit-browser, a web browser for small screens and large
# ones. C with GTK 4, libadwaita and WebKitGTK: the one app that is not Qt, as
# docs/decisions.md says.
cmake_minimum_required(VERSION 3.25)
project(mfruitos-browser VERSION 0.1 LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET gobject-2.0 gio-2.0 libpsl)
pkg_check_modules(BROWSER REQUIRED IMPORTED_TARGET gtk4>=4.14 libadwaita-1>=1.5 webkitgtk-6.0>=2.44 epoxy gio-unix-2.0)
find_program(COMPILE_RESOURCES glib-compile-resources REQUIRED)

# What knows nothing of windows, for the program and the tests.
add_library(browsercore STATIC src/address.h src/address.c src/library.h src/library.c)
target_include_directories(browsercore PUBLIC src)
target_compile_options(browsercore PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(browsercore PUBLIC PkgConfig::GLIB)

set(resources "${CMAKE_CURRENT_BINARY_DIR}/resources.c")
add_custom_command(OUTPUT "${resources}"
    COMMAND "${COMPILE_RESOURCES}" --generate-source "--target=${resources}"
        "--sourcedir=${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/src/mfruit-browser.gresource.xml"
    DEPENDS src/mfruit-browser.gresource.xml src/style.css
    VERBATIM)
# The window and all that is in it, which the program and its test share.
add_library(browserwindow STATIC
    src/glyph.h src/glyph.c
    src/graphics.h src/graphics.c
    src/look.h src/look.c
    src/start.h src/start.c
    src/tab.h src/tab.c
    src/window.h src/window.c)
target_compile_options(browserwindow PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(browserwindow PUBLIC browsercore PkgConfig::BROWSER)
add_executable(mfruit-browser src/main.c "${resources}")
target_compile_options(mfruit-browser PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_compile_definitions(mfruit-browser PRIVATE MFRUITOS_BROWSER_VERSION="${PROJECT_VERSION}")
target_link_libraries(mfruit-browser PRIVATE browserwindow)

install(TARGETS mfruit-browser RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES org.mfruitos.Browser.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES org.mfruitos.Browser.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
install(FILES mfruit-browser.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
    enable_testing()
    # What was typed: an address or a search.
    add_executable(test-address tests/test-address.c)
    target_link_libraries(test-address PRIVATE browsercore)
    add_test(NAME address COMMAND test-address)
    # Bookmarks, history and tabs, also after a power cut.
    add_executable(test-library tests/test-library.c)
    target_link_libraries(test-library PRIVATE browsercore)
    add_test(NAME library COMMAND test-library)
    # The window with real pages, which the test serves itself, in a compositor
    # of its own; skipped without weston.
    add_executable(test-window tests/test-window.c "${resources}")
    target_compile_definitions(test-window PRIVATE TEST_PAGES="${CMAKE_CURRENT_SOURCE_DIR}/tests/pages")
    target_link_libraries(test-window PRIVATE browserwindow)
    add_test(NAME window COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/on-a-screen.sh" "$<TARGET_FILE:test-window>")
    set_tests_properties(window PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    # It says its version without a screen.
    add_test(NAME version COMMAND mfruit-browser --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "mfruit-browser ${PROJECT_VERSION}")
endif()
