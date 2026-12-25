# Included by every game. Provides mist_add_game(<name> <sources...>).
include_guard()
get_filename_component(MIST_SDK "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_subdirectory("${MIST_SDK}/engine" "${CMAKE_BINARY_DIR}/engine")

function(mist_add_game name)
  # entry.cpp is compiled into the game, not the library, so the platform's
  # entry point (main, or SDL_main on Android) is always linked in.
  if(ANDROID)
    add_library(${name} SHARED ${ARGN} "${MIST_SDK}/engine/src/entry.cpp")
    set_target_properties(${name} PROPERTIES OUTPUT_NAME main)
  else()
    add_executable(${name} ${ARGN} "${MIST_SDK}/engine/src/entry.cpp")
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
    # Tells `mist run` what to launch.
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mist_run_target" CONTENT "$<TARGET_FILE:${name}>")
  endif()
  target_link_libraries(${name} PRIVATE mist)
endfunction()
