cmake_minimum_required(VERSION 3.20)
project(Assignment2 C CXX)
set(CMAKE_CXX_STANDARD 17)

add_library(glad src/glad.c)
target_include_directories(glad PUBLIC include)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GLFW3 REQUIRED IMPORTED_TARGET glfw3)

# Add GLM (header-only, so include path only)
find_path(GLM_INCLUDE_DIR glm/glm.hpp
    HINTS /opt/homebrew/include /usr/local/include
)
if (NOT GLM_INCLUDE_DIR)
    message(FATAL_ERROR "GLM not found. Install it with 'brew install glm'")
endif()

set(SOURCES
    main.cpp
)

foreach(src ${SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_include_directories(${name} PRIVATE ${GLM_INCLUDE_DIR})
    target_link_libraries(${name} PRIVATE glad PkgConfig::GLFW3)
    if(APPLE)
        target_link_libraries(${name} PRIVATE "-framework OpenGL" "-framework Cocoa" "-framework IOKit" "-framework CoreVideo")
    else()
        find_package(OpenGL REQUIRED)
        target_link_libraries(${name} PRIVATE OpenGL::GL)
    endif()
endforeach()
