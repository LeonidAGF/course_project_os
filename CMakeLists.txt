cmake_minimum_required(VERSION 3.14)
project(cp C)

set(CMAKE_C_STANDARD 11)

add_library(lib
        src/user.c
        src/game.c
        src/lobby.c
        src/net.c
        src/utils.c
        src/server_state.c
        src/client_state.c
        src/server_logic.c
        src/client_logic.c
)

target_include_directories(lib PUBLIC src)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
include(FetchContent)
FetchContent_Declare(zeromq GIT_REPOSITORY https://github.com/zeromq/libzmq.git GIT_TAG v4.3.5 )
FetchContent_MakeAvailable(zeromq)

target_link_libraries(lib PUBLIC libzmq)

find_package(Threads REQUIRED)

add_executable(client client.c)
add_executable(server server.c)

target_link_libraries(client PRIVATE lib Threads::Threads)
target_link_libraries(server PRIVATE lib Threads::Threads)