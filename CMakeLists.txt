cmake_minimum_required(VERSION 3.14)
project(GPUClothSim LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)

# ---- GLFW: use the system copy if present, otherwise download it ----
find_package(glfw3 3.3 QUIET)
if(NOT glfw3_FOUND)
  message(STATUS "GLFW not found on system - fetching from GitHub")
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4)
  FetchContent_MakeAvailable(glfw)
endif()

# ---- GLM (header only) ----
find_package(glm QUIET)
if(NOT glm_FOUND AND NOT TARGET glm::glm)
  message(STATUS "GLM not found on system - fetching from GitHub")
  FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1)
  FetchContent_MakeAvailable(glm)
endif()

# ---- GLAD (generated OpenGL 4.3 core loader, committed in external/) ----
add_library(glad STATIC external/glad/src/gl.c)
target_include_directories(glad PUBLIC external/glad/include)

add_executable(clothsim
  src/main.cpp
  src/Scene.cpp
  src/Shader.cpp
  src/ClothCPU.cpp
  src/ClothGPU.cpp
  src/Renderer.cpp
  src/Benchmark.cpp
  src/Screenshot.cpp)
target_include_directories(clothsim PRIVATE src external/stb)
target_link_libraries(clothsim PRIVATE glad glfw glm::glm)
if(UNIX AND NOT APPLE)
  target_link_libraries(clothsim PRIVATE dl pthread)
endif()

# Shaders are loaded at run time. The program looks next to the exe first, then in the
# source folder (path baked in below), so it works from Visual Studio, CLion or the command line.
target_compile_definitions(clothsim PRIVATE CLOTH_SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders/")
add_custom_command(TARGET clothsim POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:clothsim>/shaders
  COMMENT "Copying shaders next to the executable")
