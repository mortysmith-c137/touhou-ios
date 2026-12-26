cmake_minimum_required(VERSION 3.21)
project(TouhouPort LANGUAGES C CXX)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(UPSTREAM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/vendor/touhou-engine")
set(GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

# ---------------------------------------------------------------------------
# SDL3 stack (one pinned copy for the app and every game core). Prefer
# the pinned vendored sources: mixing a system SDL3 with vendored SDL_image
# or SDL_ttf can leave those projects without the SDL3::Headers target.
# ---------------------------------------------------------------------------
set(VENDORED_SDL "${UPSTREAM_ROOT}/ports/th06/vendored")
if(EXISTS "${VENDORED_SDL}/SDL/CMakeLists.txt" AND
   EXISTS "${VENDORED_SDL}/SDL_image/CMakeLists.txt" AND
   EXISTS "${VENDORED_SDL}/SDL_ttf/CMakeLists.txt")
  # SDL_image selects its SDL target from BUILD_SHARED_LIBS, independently
  # of SDL_SHARED/SDL_STATIC. Keep the whole vendored stack static so it
  # requests SDL3::SDL3 (which the vendored SDL target provides), rather
  # than the disabled SDL3::SDL3-shared target.
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_BACKEND_STB ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_BACKEND_IMAGEIO OFF CACHE BOOL "" FORCE)
  # SDL3 already provides a PNG decoder. Avoid pulling host/system libpng
  # into the pinned static stack (and keep APNG optional).
  set(SDLIMAGE_PNG_LIBPNG OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_AVIF OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_BMP OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_GIF OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_JXL OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_LBM OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_PCX OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_PNM OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_QOI OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_SVG OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_TGA OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_TIF OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_WEBP OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_XCF OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_XPM OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_XV OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_JPG ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_PNG ON CACHE BOOL "" FORCE)
  set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
  set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
  # Color-emoji support is optional and its vendored PlutoSVG sources are not
  # present in this checkout.
  set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)
  add_subdirectory("${VENDORED_SDL}/SDL" "${CMAKE_BINARY_DIR}/_sdl" EXCLUDE_FROM_ALL)
  add_subdirectory("${VENDORED_SDL}/SDL_image" "${CMAKE_BINARY_DIR}/_sdl_image" EXCLUDE_FROM_ALL)
  add_subdirectory("${VENDORED_SDL}/SDL_ttf" "${CMAKE_BINARY_DIR}/_sdl_ttf" EXCLUDE_FROM_ALL)
else()
  message(FATAL_ERROR
    "The vendored SDL3, SDL3_image and SDL3_ttf sources are required under "
    "'vendor/touhou-engine/ports/th06/vendored'.")
endif()

# ---------------------------------------------------------------------------
# Generate namespace-isolated native game cores from upstream ports.
# ---------------------------------------------------------------------------
set(CORE_SOURCES)
if(EXISTS "${UPSTREAM_ROOT}/ports/th06")
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(CORE_ARGS
    --upstream "${UPSTREAM_ROOT}"
    --out "${GEN_DIR}"
    --ports 6,7)
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    list(APPEND CORE_ARGS --ios)
  endif()
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_cores.py" ${CORE_ARGS}
    RESULT_VARIABLE CORE_GEN_RESULT
    OUTPUT_VARIABLE CORE_GEN_OUT
    ERROR_VARIABLE CORE_GEN_ERR)
  message(STATUS "${CORE_GEN_OUT}")
  if(CORE_GEN_ERR)
    message(STATUS "${CORE_GEN_ERR}")
  endif()
  if(NOT CORE_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "Core generation failed: ${CORE_GEN_ERR}")
  endif()
  include("${GEN_DIR}/cores.cmake")
  list(APPEND CORE_SOURCES "${GEN_DIR}/cores_generated.cpp")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${UPSTREAM_ROOT}/ports")
else()
  file(WRITE "${GEN_DIR}/cores_generated.cpp"
    "namespace tp { void registerCores() {} }\n")
  list(APPEND CORE_SOURCES "${GEN_DIR}/cores_generated.cpp")
  message(STATUS "Upstream ports not checked out; building library-only app.")
endif()

# ---------------------------------------------------------------------------
# Single native application: library + all built-in cores.
# ---------------------------------------------------------------------------
add_executable(TouhouPort MACOSX_BUNDLE
  src/main.cpp
  src/cores.cpp
  src/library.cpp
  src/overlay.cpp
  src/ui.cpp
  ${CORE_SOURCES})

target_include_directories(TouhouPort PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(TouhouPort PRIVATE
  SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
foreach(CORE_TARGET IN LISTS TP_CORE_TARGETS)
  target_link_libraries(TouhouPort PRIVATE "${CORE_TARGET}")
endforeach()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set_target_properties(TouhouPort PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "TouhouPort"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.touhouport.app"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0.0"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist")
  target_link_libraries(TouhouPort PRIVATE
    "-framework OpenGLES" "-framework AVFoundation" "-framework CoreAudio"
    "-framework AudioToolbox" "-framework AudioUnit" "-framework CoreGraphics"
    "-framework QuartzCore" "-framework UIKit" "-framework Foundation")
endif()

if(EXISTS "${UPSTREAM_ROOT}/common/fonts/msgothic.ttc")
  add_custom_command(TARGET TouhouPort POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${UPSTREAM_ROOT}/common/fonts/msgothic.ttc"
      "$<TARGET_FILE_DIR:TouhouPort>/msgothic.ttc"
    VERBATIM)
endif()
if(EXISTS "${UPSTREAM_ROOT}/common/fonts/Umefont.LICENSE.html")
  add_custom_command(TARGET TouhouPort POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${UPSTREAM_ROOT}/common/fonts/Umefont.LICENSE.html"
      "$<TARGET_FILE_DIR:TouhouPort>/Umefont.LICENSE.html"
    VERBATIM)
endif()
add_custom_command(TARGET TouhouPort POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    "$<TARGET_FILE_DIR:TouhouPort>/THIRD_PARTY_NOTICES.md"
  VERBATIM)
