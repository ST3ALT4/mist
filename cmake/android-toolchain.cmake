# Finds the Android SDK and its newest NDK, and hands over to the NDK's own toolchain file.
if(DEFINED ENV{ANDROID_HOME})
  file(TO_CMAKE_PATH "$ENV{ANDROID_HOME}" MIST_ANDROID_HOME)
else()
  file(TO_CMAKE_PATH "$ENV{HOME}/Android/Sdk" MIST_ANDROID_HOME)
endif()
file(GLOB ndks "${MIST_ANDROID_HOME}/ndk/*/build/cmake/android.toolchain.cmake")
if(NOT ndks)
  message(FATAL_ERROR "no Android NDK in ${MIST_ANDROID_HOME}/ndk (set ANDROID_HOME if the SDK is elsewhere)")
endif()
list(SORT ndks COMPARE NATURAL ORDER DESCENDING)
list(GET ndks 0 ndk)

set(ANDROID_ABI arm64-v8a)
set(ANDROID_PLATFORM android-33) # the first with Vulkan 1.3; also the app's minimum
include("${ndk}")
