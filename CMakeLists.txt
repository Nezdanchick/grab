cmake_minimum_required(VERSION 3.10)
project(grab C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(X11 REQUIRED)

add_executable(grab
    src/main.c
    src/buffer.c
    src/clipboard.c
    src/walker.c
)

target_include_directories(grab PRIVATE include ${X11_INCLUDE_DIR})
target_link_libraries(grab PRIVATE ${X11_LIBRARIES})

include(GNUInstallDirs)
install(TARGETS grab RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES man/grab.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
