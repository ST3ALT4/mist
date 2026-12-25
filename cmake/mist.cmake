# Included by every game. Provides
#   mist_add_game(<name> <sources...> [APP_ID com.example.game] [TITLE "My Game"])
# APP_ID and TITLE are for Android: the app's unique, permanent name and the one people
# see. Its version is that of the game's project().
include_guard()
get_filename_component(MIST_SDK "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_subdirectory("${MIST_SDK}/engine" "${CMAKE_BINARY_DIR}/engine")

if(ANDROID)
  include("${MIST_SDK}/cmake/android.cmake")
endif()

function(mist_add_game name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "APP_ID;TITLE" "")
  set(sources ${arg_UNPARSED_ARGUMENTS})
  # entry.cpp is compiled into the game, not the library, so the platform's
  # entry point (main, or SDL_main on Android) is always linked in.
  if(ANDROID)
    add_library(${name} SHARED ${sources} "${MIST_SDK}/engine/src/entry.cpp")
    set_target_properties(${name} PROPERTIES OUTPUT_NAME main)
    if(NOT arg_TITLE)
      set(arg_TITLE "${name}")
    endif()
    if(NOT arg_APP_ID)
      string(MAKE_C_IDENTIFIER "game_${name}" arg_APP_ID)
      set(arg_APP_ID "com.example.${arg_APP_ID}")
    endif()
    set(shaders "${CMAKE_CURRENT_BINARY_DIR}/apk/built_assets/shaders")
    mist_game_shaders(${name} "${shaders}")
    mist_add_apk(${name} "${arg_APP_ID}" "${arg_TITLE}")
  else()
    add_executable(${name} ${sources} "${MIST_SDK}/engine/src/entry.cpp")
    # The game's own build directory, so that several games can share a build tree.
    set(bin "${CMAKE_CURRENT_BINARY_DIR}/bin")
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${bin}")
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    set(dst "${bin}/assets")
    file(MAKE_DIRECTORY "${bin}")
    if(NOT EXISTS "${src}")
    elseif(WIN32)
      add_custom_command(TARGET ${name} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${src}" "${dst}")
    else()
      file(CREATE_LINK "${src}" "${dst}" SYMBOLIC)
    endif()
    mist_game_shaders(${name} "${bin}/shaders")
    # Lets the running game compile its shaders again when they change; see engine/src/shader_watch.h.
    file(GENERATE OUTPUT "${bin}/shaders/watch"
      CONTENT "${CMAKE_COMMAND}\n${CMAKE_BINARY_DIR}\n${name}_shaders\n${CMAKE_CURRENT_SOURCE_DIR}/shaders\n${MIST_SDK}/engine/shaders\n"
      CONDITION $<CONFIG:Debug>)
    # Tells `mist run` what to launch.
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mist_run_target" CONTENT "$<TARGET_FILE:${name}>")
  endif()
  target_link_libraries(${name} PRIVATE mist)
endfunction()
