# What Settings and the shell build of the compositor's protocol for its
# screens, for displayserver.cpp. Needs PkgConfig::WAYLAND_CLIENT and
# WAYLAND_SCANNER.
#
# wlr-output-management, with which the compositor sets the screens: a header
# for the client (and one for the tests' compositor), and what both share.
set(protocol wlr-output-management-unstable-v1)
set(protocol_xml "${CMAKE_CURRENT_LIST_DIR}/protocols/${protocol}.xml")
foreach(part "client-header;client-protocol.h" "server-header;server-protocol.h" "private-code;protocol.c")
    list(GET part 0 what)
    list(GET part 1 suffix)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/protocols/${protocol}-${suffix}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/protocols"
        COMMAND "${WAYLAND_SCANNER}" ${what} "${protocol_xml}"
            "${CMAKE_CURRENT_BINARY_DIR}/protocols/${protocol}-${suffix}"
        DEPENDS "${protocol_xml}"
        VERBATIM)
endforeach()
add_library(outputprotocol STATIC
    "${CMAKE_CURRENT_BINARY_DIR}/protocols/${protocol}-protocol.c"
    "${CMAKE_CURRENT_BINARY_DIR}/protocols/${protocol}-client-protocol.h"
    "${CMAKE_CURRENT_BINARY_DIR}/protocols/${protocol}-server-protocol.h")
target_include_directories(outputprotocol PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/protocols")
target_link_libraries(outputprotocol PUBLIC PkgConfig::WAYLAND_CLIENT)
# Of the shell it is linked into a module that is loaded at run time.
set_target_properties(outputprotocol PROPERTIES POSITION_INDEPENDENT_CODE ON)
