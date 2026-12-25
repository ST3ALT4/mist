# Packs a game into an APK with the SDK's own tools; there is no Gradle.
# Expects cmake/android-toolchain.cmake as the toolchain file.
find_package(Java 17 REQUIRED COMPONENTS Development)
get_filename_component(java_bin "${Java_JAVAC_EXECUTABLE}" DIRECTORY)
find_program(KEYTOOL keytool HINTS "${java_bin}" REQUIRED)

# The newest version of each, leaving out previews such as 38.0.0-rc1.
function(mist_newest out pattern regex)
  file(GLOB found "${MIST_ANDROID_HOME}/${pattern}")
  list(FILTER found INCLUDE REGEX "${regex}")
  if(NOT found)
    message(FATAL_ERROR "nothing matches ${MIST_ANDROID_HOME}/${pattern}; install it with the SDK manager")
  endif()
  list(SORT found COMPARE NATURAL ORDER DESCENDING)
  list(GET found 0 newest)
  set(${out} "${newest}" PARENT_SCOPE)
endfunction()
mist_newest(ANDROID_TOOLS "build-tools/*" "/[0-9.]+$")
mist_newest(ANDROID_JAR_DIR "platforms/*" "/android-[0-9.]+$")
set(ANDROID_JAR "${ANDROID_JAR_DIR}/android.jar")
string(REGEX REPLACE ".*/android-([0-9]+).*" "\\1" MIST_TARGET_SDK "${ANDROID_JAR_DIR}")
if(CMAKE_HOST_WIN32)
  set(bat .bat)
endif()

# Phones have no Vulkan validation layers, so debug builds bring their own.
set(MIST_LAYER)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(version 1.4.370.0)
  set(dir "${MIST_SDK}/third_party/vulkan-validation-android-${version}")
  set(MIST_LAYER "${dir}/${ANDROID_ABI}/libVkLayer_khronos_validation.so")
  if(NOT EXISTS "${MIST_LAYER}")
    message(STATUS "mist: fetching the Vulkan validation layers for Android (32 MB)")
    set(file "android-binaries-${version}")
    file(DOWNLOAD
      "https://github.com/KhronosGroup/Vulkan-ValidationLayers/releases/download/vulkan-sdk-${version}/${file}.tar.gz"
      "${dir}.tar.gz"
      EXPECTED_HASH SHA256=357923ad096d880770f14de0c7a1c88f4b151dc8c73760358ee63008e3ba057e)
    file(ARCHIVE_EXTRACT INPUT "${dir}.tar.gz" DESTINATION "${dir}.tmp")
    file(REMOVE_RECURSE "${dir}")
    file(RENAME "${dir}.tmp/${file}" "${dir}")
    file(REMOVE_RECURSE "${dir}.tmp" "${dir}.tar.gz")
  endif()
endif()

# `mist_add_apk(<target> <app id> <title>)` for a shared library target.
function(mist_add_apk name id title)
  set(out "${CMAKE_CURRENT_BINARY_DIR}/apk")
  file(MAKE_DIRECTORY "${out}")

  # Java: SDL's activity and ours on top of it.
  get_target_property(sdl SDL3::SDL3 SOURCE_DIR)
  set(sdl_java "${sdl}/android-project/app/src/main/java")
  file(GLOB java "${sdl_java}/org/libsdl/app/*.java")
  list(APPEND java "${MIST_SDK}/engine/android/GameActivity.java")
  add_custom_command(
    OUTPUT "${out}/dex/classes.dex"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${out}/classes" "${out}/dex"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${out}/classes" "${out}/dex"
    COMMAND ${Java_JAVAC_EXECUTABLE} -nowarn -Xlint:none -XDignore.symbol.file --release 17
            -classpath "${ANDROID_JAR}" -d "${out}/classes" ${java}
    COMMAND ${Java_JAR_EXECUTABLE} cf "${out}/classes.jar" -C "${out}/classes" .
    COMMAND "${ANDROID_TOOLS}/d8${bat}" --release --min-api ${ANDROID_PLATFORM_LEVEL}
            --lib "${ANDROID_JAR}" --output "${out}/dex" "${out}/classes.jar"
    DEPENDS ${java}
    COMMENT "javac, d8"
    VERBATIM)

  # Manifest, resources and assets.
  set(MIST_APP_ID "${id}")
  string(REPLACE "&" "&amp;" title "${title}")
  string(REPLACE "<" "&lt;" title "${title}")
  string(REPLACE "\"" "&quot;" MIST_APP_TITLE "${title}")
  set(MIST_VERSION "${PROJECT_VERSION}")
  if(NOT MIST_VERSION)
    set(MIST_VERSION 0.1)
  endif()
  string(REPLACE "." ";" v "${MIST_VERSION};0;0")
  list(GET v 0 major)
  list(GET v 1 minor)
  list(GET v 2 patch)
  math(EXPR MIST_VERSION_CODE "${major} * 10000 + ${minor} * 100 + ${patch}")
  set(MIST_ICON)
  file(COPY "${MIST_SDK}/engine/android/res" DESTINATION "${out}")
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
    set(MIST_ICON "android:icon=\"@mipmap/icon\"")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/icon.png" "${out}/res/mipmap-xxxhdpi/icon.png" COPYONLY)
  endif()
  configure_file("${MIST_SDK}/engine/android/AndroidManifest.xml.in" "${out}/AndroidManifest.xml" @ONLY)
  file(GLOB_RECURSE resources CONFIGURE_DEPENDS "${out}/res/*")
  set(assets)
  set(asset_args)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    file(GLOB_RECURSE assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
    set(asset_args -A "${CMAKE_CURRENT_SOURCE_DIR}/assets")
  endif()
  if(MIST_COMPILED_SHADERS)
    list(APPEND assets ${MIST_COMPILED_SHADERS})
    list(APPEND asset_args -A "${out}/built_assets")
  endif()
  add_custom_command(
    OUTPUT "${out}/base.apk"
    COMMAND "${ANDROID_TOOLS}/aapt2" compile --dir "${out}/res" -o "${out}/res.zip"
    COMMAND "${ANDROID_TOOLS}/aapt2" link -I "${ANDROID_JAR}" --manifest "${out}/AndroidManifest.xml"
            --min-sdk-version ${ANDROID_PLATFORM_LEVEL} --target-sdk-version ${MIST_TARGET_SDK}
            $<$<CONFIG:Debug>:--debug-mode> ${asset_args} -o "${out}/base.apk" "${out}/res.zip"
    DEPENDS "${out}/AndroidManifest.xml" ${resources} ${assets}
    COMMENT "aapt2"
    VERBATIM COMMAND_EXPAND_LISTS)

  # The usual shared debug key, so that builds replace each other on a device.
  file(TO_CMAKE_PATH "$ENV{HOME}/.android/debug.keystore" key)
  if(NOT EXISTS "${key}")
    file(MAKE_DIRECTORY "$ENV{HOME}/.android")
    execute_process(
      COMMAND ${KEYTOOL} -genkeypair -keystore "${key}" -storepass android -keypass android -alias androiddebugkey
              -dname "CN=Android Debug,O=Android,C=US" -keyalg RSA -keysize 2048 -validity 10000
      COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET ERROR_QUIET)
  endif()

  # Libraries are stored uncompressed and page aligned, so that Android loads them
  # straight from the APK. 16 KB pages are what newer phones use.
  set(apk "${CMAKE_CURRENT_BINARY_DIR}/${name}.apk")
  set(libs "${out}/stage/lib/${ANDROID_ABI}")
  set(copy_layer)
  if(MIST_LAYER)
    set(copy_layer COMMAND ${CMAKE_COMMAND} -E copy "${MIST_LAYER}" "${libs}")
  endif()
  add_custom_command(
    OUTPUT "${apk}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${libs}"
    COMMAND ${CMAKE_STRIP} --strip-unneeded -o "${libs}/libmain.so" "$<TARGET_FILE:${name}>"
    COMMAND ${CMAKE_STRIP} --strip-unneeded -o "${libs}/libSDL3.so" "$<TARGET_FILE:SDL3::SDL3>"
    ${copy_layer}
    COMMAND ${CMAKE_COMMAND} -E copy "${out}/base.apk" "${out}/unaligned.apk"
    COMMAND ${Java_JAR_EXECUTABLE} uf0M "${out}/unaligned.apk" -C "${out}/stage" lib -C "${out}/dex" classes.dex
    COMMAND "${ANDROID_TOOLS}/zipalign" -f -P 16 4 "${out}/unaligned.apk" "${out}/aligned.apk"
    COMMAND "${ANDROID_TOOLS}/apksigner${bat}" sign --ks "${key}" --ks-pass pass:android --out "${apk}"
            "${out}/aligned.apk"
    DEPENDS ${name} SDL3::SDL3 "${out}/base.apk" "${out}/dex/classes.dex"
    COMMENT "${name}.apk"
    VERBATIM)
  add_custom_target(${name}_apk ALL DEPENDS "${apk}")

  # Tells `mist run` what to install and launch.
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mist_run_target" "${apk}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mist_app_id" "${id}")
endfunction()
