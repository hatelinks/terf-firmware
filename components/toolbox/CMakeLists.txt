idf_component_register(
    SRCS
        "version.c"
        "microtar.c"
        "pipe.c"
        "md5_calc.c"
        "hex.c"
        "args.c"
        "dir_walk.c"
        "compress.c"
        "value_index.c"
        "path.c"
        "name_generator.c"
        "strint.c"
        "property.c"
        "saved_struct.c"
        "float_tools.c"
        "manchester_decoder.c"
        "manchester_encoder.c"
        "settings_helpers/submenu_based.c"
        "tar/tar_archive.c"
        "cli/cli_ansi.c"
        "cli/cli_command.c"
        "cli/cli_registry.c"
        "cli/shell/cli_shell.c"
        "cli/shell/cli_shell_completions.c"
        "cli/shell/cli_shell_line.c"
        "stream/stream.c"
        "stream/file_stream.c"
        "stream/string_stream.c"
        "stream/buffered_file_stream.c"
        "stream/stream_cache.c"
        "bit_buffer.c"
        "simple_array.c"
        "keys_dict.c"
        "pretty_format.c"
        "../../lib/toolbox/protocols/protocol_dict.c"
        "../../lib/toolbox/pulse_protocols/pulse_glue.c"
        "../../lib/toolbox/buffer_stream.c"
        "../../lib/toolbox/varint.c"
        "../../lib/toolbox/str_buffer.c"
    INCLUDE_DIRS "." "stream" "../../lib/toolbox/protocols" "../../lib/toolbox/pulse_protocols" "../.."
    REQUIRES mlib furi storage flipper_application loader gui archive mbedtls
    PRIV_REQUIRES heatshrink
)

# Git commit and branch shown in the boot log, About and CLI. Captured at configure time.
find_package(Git QUIET)
set(_terf_git_hash "unknown")
set(_terf_git_branch "unknown")
set(_terf_git_dirty 0)
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -c safe.directory=* rev-parse --short=8 HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
    if(_rc EQUAL 0 AND _out)
        set(_terf_git_hash "${_out}")
    endif()
    if(DEFINED ENV{GITHUB_HEAD_REF} AND NOT "$ENV{GITHUB_HEAD_REF}" STREQUAL "")
        set(_terf_git_branch "$ENV{GITHUB_HEAD_REF}")
    elseif(DEFINED ENV{GITHUB_REF_NAME} AND NOT "$ENV{GITHUB_REF_NAME}" STREQUAL "")
        set(_terf_git_branch "$ENV{GITHUB_REF_NAME}")
    else()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -c safe.directory=* rev-parse --abbrev-ref HEAD
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
        if(_rc EQUAL 0 AND _out)
            set(_terf_git_branch "${_out}")
        endif()
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -c safe.directory=* status --porcelain --untracked-files=no
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
    if(_rc EQUAL 0 AND _out)
        set(_terf_git_dirty 1)
    endif()
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    TERF_GIT_HASH="${_terf_git_hash}"
    TERF_GIT_BRANCH="${_terf_git_branch}"
    TERF_GIT_DIRTY=${_terf_git_dirty})
