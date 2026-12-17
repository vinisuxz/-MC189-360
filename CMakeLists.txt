
cmake_minimum_required(VERSION 3.25)

project(MC189_360 C)

add_executable(MC189_360
    main.c
    src/world.c
)

set_target_properties(MC189_360 PROPERTIES
    C_STANDARD 17
    C_EXTENSIONS ON
)

target_compile_options(MC189_360 PRIVATE
    -Wall
    -Wextra
    -Werror
)

xsdk_add_shaders(MC189_360 terrain.vert terrain.frag)

xsdk_add_xex(MC189_360
    NAME "Minecraft 1.8.9"
)
