cmake_minimum_required(VERSION 3.21)
project(TouhouPort LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON  CACHE BOOL "" FORCE)
set(SDL_TEST   OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL2
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-2.30.9)
FetchContent_MakeAvailable(SDL2)

set(SRC src/main.cpp src/pbg3.cpp)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  add_executable(TouhouPort MACOSX_BUNDLE ${SRC})
  set_target_properties(TouhouPort PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.example.touhouport"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "13.0"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO")
  target_link_libraries(TouhouPort PRIVATE SDL2::SDL2main SDL2::SDL2-static
    "-framework UIKit" "-framework Foundation" "-framework AVFoundation"
    "-framework CoreMotion" "-framework Metal" "-framework QuartzCore"
    "-framework OpenGLES" "-framework GameController" "-framework CoreHaptics"
    "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreGraphics"
    "-framework CoreBluetooth" "-framework ImageIO" "-framework MobileCoreServices"
    "-framework CoreVideo" "-framework CoreFoundation" "-ObjC")
else()
  add_executable(TouhouPort ${SRC})
  target_link_libraries(TouhouPort PRIVATE SDL2::SDL2main SDL2::SDL2-static)
endif()
