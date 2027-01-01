# typingrule.h, for a program or module: typing_rule(<target>). With
# BUILD_TESTING, typing_rule_test() adds its test, against a compositor of the
# test's own. Needs Qt6 WaylandClient with its private headers.
set(typing_rule_dir "${CMAKE_CURRENT_LIST_DIR}")

function(typing_rule target)
    target_sources(${target} PRIVATE "${typing_rule_dir}/typingrule.h" "${typing_rule_dir}/typingrule.cpp")
    target_link_libraries(${target} PRIVATE Qt6::GuiPrivate Qt6::WaylandClientPrivate)
endfunction()

# Needs PkgConfig::WAYLAND_SERVER and WAYLAND_SCANNER.
function(typing_rule_test)
    set(made "${CMAKE_CURRENT_BINARY_DIR}/typing-protocols")
    set(sources)
    foreach(protocol xdg-shell text-input-unstable-v3)
        set(xml "${typing_rule_dir}/tests/protocols/${protocol}.xml")
        foreach(part "server-header;server-protocol.h" "private-code;protocol.c")
            list(GET part 0 what)
            list(GET part 1 suffix)
            add_custom_command(OUTPUT "${made}/${protocol}-${suffix}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${made}"
                COMMAND "${WAYLAND_SCANNER}" ${what} "${xml}" "${made}/${protocol}-${suffix}"
                DEPENDS "${xml}"
                VERBATIM)
            list(APPEND sources "${made}/${protocol}-${suffix}")
        endforeach()
    endforeach()
    qt_add_executable(tst_typing "${typing_rule_dir}/tests/tst_typing.cpp" "${typing_rule_dir}/tests/mocktyping.h"
        "${typing_rule_dir}/tests/mocktyping.cpp" ${sources})
    target_include_directories(tst_typing PRIVATE "${made}" "${typing_rule_dir}" "${typing_rule_dir}/tests")
    target_link_libraries(tst_typing PRIVATE PkgConfig::WAYLAND_SERVER Qt6::Gui Qt6::Test)
    typing_rule(tst_typing)
    add_test(NAME typing COMMAND tst_typing)
endfunction()
