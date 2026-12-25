# Compiles Slang shaders.
include_guard()
find_program(SLANGC slangc HINTS /opt/slang/bin "$ENV{VULKAN_SDK}/bin" REQUIRED)

# Writes a file that joins the engine's part of a shader (mesh, sprite or effect) to the
# game's, and returns its path.
function(mist_join_shader out kind file)
  get_filename_component(name "${file}" NAME_WE)
  set(joined "${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.${kind}.slang")
  file(CONFIGURE OUTPUT "${joined}" @ONLY
    CONTENT "#include \"@MIST_SDK@/engine/shaders/@kind@.slang\"\n#include \"@file@\"\n")
  set(${out} "${joined}" PARENT_SCOPE)
endfunction()

# `include` is one more directory to look for modules in, or empty. Further arguments go to slangc.
function(mist_compile_shader out source include)
  set(includes -I "${MIST_SDK}/engine/shaders")
  if(include)
    list(APPEND includes -I "${include}")
  endif()
  get_filename_component(name "${source}" NAME)
  # Not beside the output, which may be packed into an APK.
  get_filename_component(depfile "${out}" NAME)
  set(depfile "${CMAKE_CURRENT_BINARY_DIR}/shaders/${depfile}.d")
  add_custom_command(
    OUTPUT "${out}"
    COMMAND ${SLANGC} "${source}" ${includes}
            -target spirv -profile spirv_1_5 -fvk-use-entrypoint-name
            -matrix-layout-column-major -warnings-as-errors all ${ARGN} -o "${out}" -depfile "${depfile}"
    DEPENDS "${source}"
    DEPFILE "${depfile}" # what it includes and imports
    COMMENT "slangc ${name}"
    VERBATIM)
endfunction()

# Compiles all of the game's shaders/*.surface.slang and shaders/*.effect.slang into the
# directory `out`. Other files there can be imported by these.
function(mist_game_shaders game out)
  set(dir "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
  file(GLOB files CONFIGURE_DEPENDS "${dir}/*.surface.slang" "${dir}/*.effect.slang")
  file(MAKE_DIRECTORY "${out}")
  set(compiled)
  foreach(file ${files})
    get_filename_component(name "${file}" NAME_WE)
    if(file MATCHES "\\.surface\\.slang$")
      set(kinds mesh sprite)
    else()
      set(kinds effect)
    endif()
    foreach(kind ${kinds})
      mist_join_shader(source ${kind} "${file}")
      mist_compile_shader("${out}/${name}.${kind}.spv" "${source}" "${dir}")
      list(APPEND compiled "${out}/${name}.${kind}.spv")
    endforeach()
  endforeach()
  add_custom_target(${game}_shaders DEPENDS ${compiled})
  add_dependencies(${game} ${game}_shaders)
  set(MIST_COMPILED_SHADERS "${compiled}" PARENT_SCOPE)
endfunction()
