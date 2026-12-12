# archer-helper: the privileged side, started by pkexec. Plain C++20, no Qt, so it stays small
# and its parsing can be tested without root. ARCHER_HELPER_PATH (set in the top-level
# CMakeLists.txt) is where it is installed; the polkit policy and the GUI both use that path.

# Parsing, validation and the database refresh decision, shared with the unit tests.
add_library(archer_helper_core STATIC
    HelperCommands.cpp
    HelperCommands.h
    HelperProtocol.h
    RefreshDecision.cpp
    RefreshDecision.h
    DriverPackages.h
)
target_include_directories(archer_helper_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(archer-helper main.cpp)
target_link_libraries(archer-helper PRIVATE archer_helper_core)

install(TARGETS archer-helper
    RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}
)

configure_file(
    ${CMAKE_SOURCE_DIR}/data/org.arkalinuxgui.archer.policy.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.arkalinuxgui.archer.policy
    @ONLY
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.arkalinuxgui.archer.policy
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/polkit-1/actions
)
