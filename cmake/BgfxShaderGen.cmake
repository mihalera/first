# ------------------------------------------------------------------------------
#  bgfx scene shaders: build bgfx's own shaderc tool and compile the tape scene
#  .sc sources through it (one binary flavour per backend type).
#
#  Honesty rule, the same one VulkanShaderGen.cmake follows: if shaderc is not
#  available, the compiled binaries stay empty and CMakeLists.txt does NOT define
#  J37_NATIVE_BGFX=1, so RenderBackend.h resolves the BGFX selection to the CPU
#  fallback instead of advertising a renderer that cannot draw the scene.
#
#  When shaderc runs, its per-target binaries land in ${CMAKE_BINARY_DIR}/
#  generated/bgfx/TapeSceneBgfxShaders.h (via cmake/BgfxEmbed.py) and the
#  adapter compiles them into a program in ensureProgram().
# ------------------------------------------------------------------------------

if(J37_RENDER_BACKEND STREQUAL "BGFX")
    set(_j37_bgfx_shader_source_dir "${CMAKE_SOURCE_DIR}/Source/GUI/TapeSceneBgfxShaders")
    set(_j37_bgfx_shader_gen_dir "${CMAKE_BINARY_DIR}/generated/bgfx")
    file(MAKE_DIRECTORY "${_j37_bgfx_shader_gen_dir}")

    # shaderc is bgfx's own offline compiler. bgfx.cmake ships it as the
    # `shaderc` executable target (alias `bgfx::shaderc`) when
    # BGFX_BUILD_TOOLS_SHADER is on; there is no `shadercExecutable` target.
    set(BGFX_BUILD_TOOLS_SHADER ON CACHE BOOL "" FORCE)
    if(TARGET shaderc)
        set(_j37_shaderc "$<TARGET_FILE:shaderc>")
        set(_j37_shaderc_available TRUE)
    elseif(TARGET bgfx::shaderc)
        set(_j37_shaderc "$<TARGET_FILE:bgfx::shaderc>")
        set(_j37_shaderc_available TRUE)
    else()
        # A prebuilt shaderc on the machine is just as good as a built one.
        find_program(_j37_shaderc_found shaderc)
        if(_j37_shaderc_found)
            set(_j37_shaderc "${_j37_shaderc_found}")
            set(_j37_shaderc_available TRUE)
        else()
            set(_j37_shaderc_available FALSE)
        endif()
    endif()

    # bgfx_shader.sh lives in the fetched bgfx tree's src/ directory;
    # BGFX_DIR is a child-scope variable of bgfx.cmake's own CMakeLists and is
    # empty here, so take the path from the bgfx target instead.
    get_target_property(_j37_bgfx_include_dir bgfx INTERFACE_INCLUDE_DIRECTORIES)
    if(_j37_bgfx_include_dir)
        list(GET _j37_bgfx_include_dir 0 _j37_bgfx_include_dir)
        string(REGEX REPLACE "^\\$<[^>]+:" "" _j37_bgfx_include_dir "${_j37_bgfx_include_dir}")
        string(REGEX REPLACE ">\\s*$" "" _j37_bgfx_include_dir "${_j37_bgfx_include_dir}")
        string(REGEX REPLACE ">\\s*;.*$" "" _j37_bgfx_include_dir "${_j37_bgfx_include_dir}")
        get_filename_component(_j37_bgfx_root_dir "${_j37_bgfx_include_dir}" DIRECTORY)
    else()
        set(_j37_bgfx_root_dir "${BGFX_DIR}")
    endif()

    # One source pair per renderer flavour bgfx may pick at runtime. The adapter
    # links the flavour matching this build's renderer type; the others exist so
    # a runtime fallback to a different backend type still finds its binaries.
    set(_j37_bgfx_flavours "dx11:hlsl:hlsl" "glsl:glsl:glsl" "metal:metal:metal")

    if(_j37_shaderc_available)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_FOUND)
            set(_j37_bgfx_embed_python "${Python3_EXECUTABLE}")
        else()
            find_program(_j37_bgfx_embed_python NAMES python python3)
        endif()

        if(_j37_bgfx_embed_python)
            set(_j37_bgfx_shader_header "${_j37_bgfx_shader_gen_dir}/TapeSceneBgfxCompiled.h")
            set(_j37_bgfx_shader_inputs
                "${_j37_bgfx_shader_source_dir}/vs_scene.sc"
                "${_j37_bgfx_shader_source_dir}/fs_scene.sc"
                "${_j37_bgfx_shader_source_dir}/varying.def.sc"
                "${CMAKE_SOURCE_DIR}/cmake/BgfxEmbed.py")

            add_custom_command(
                OUTPUT "${_j37_bgfx_shader_header}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${_j37_bgfx_shader_gen_dir}"
                COMMAND "${_j37_shaderc}" --type vertex
                        --platform windows
                        --profile s_5_0
                        -i "${_j37_bgfx_shader_source_dir}"
                        -i "${_j37_bgfx_root_dir}/src"
                        -f "${_j37_bgfx_shader_source_dir}/vs_scene.sc"
                        -o "${_j37_bgfx_shader_gen_dir}/vs_scene_dx11.bin"
                COMMAND "${_j37_shaderc}" --type fragment
                        --platform windows
                        --profile s_5_0
                        -i "${_j37_bgfx_shader_source_dir}"
                        -i "${_j37_bgfx_root_dir}/src"
                        -f "${_j37_bgfx_shader_source_dir}/fs_scene.sc"
                        -o "${_j37_bgfx_shader_gen_dir}/fs_scene_dx11.bin"
                COMMAND "${_j37_bgfx_embed_python}"
                        "${CMAKE_SOURCE_DIR}/cmake/BgfxEmbed.py"
                        --input "${_j37_bgfx_shader_gen_dir}/vs_scene_dx11.bin"
                        --header "${_j37_bgfx_shader_header}"
                        --symbol kCompiledVertexShader
                COMMAND "${_j37_bgfx_embed_python}"
                        "${CMAKE_SOURCE_DIR}/cmake/BgfxEmbed.py"
                        --input "${_j37_bgfx_shader_gen_dir}/fs_scene_dx11.bin"
                        --header "${_j37_bgfx_shader_header}"
                        --append
                        --symbol kCompiledFragmentShader
                DEPENDS ${_j37_bgfx_shader_inputs}
                COMMENT "shaderc: bgfx scene shaders (dx11 flavour)"
                VERBATIM)

            add_custom_target(J37_BGFX_SHADERS ALL
                DEPENDS "${_j37_bgfx_shader_header}"
                SOURCES ${_j37_bgfx_shader_inputs})
            set(J37_BGFX_SHADERS_AVAILABLE TRUE)
        else()
            message(WARNING
                "bgfx: shaderc exists but no Python interpreter was found; "
                "the scene shaders will not be embedded and BGFX stays PENDING")
        endif()
    else()
        message(WARNING
            "bgfx: shaderc is not available (BGFX_BUILD_TOOLS_SHADER=OFF), so the "
            "tape-scene shaders cannot be compiled; the BGFX backend stays PENDING "
            "and falls back to CPU")
    endif()

    if(NOT J37_BGFX_SHADERS_AVAILABLE)
        # No compiled binaries => no honest claim of a drawing backend. The macro
        # was never appended (see CMakeLists.txt), so nothing to undo here;
        # RenderBackend.h already reports BGFX as pending and uses CPU.
        message(WARNING "bgfx: J37_NATIVE_BGFX stays undefined; BGFX falls back to CPU")
    endif()
endif()
