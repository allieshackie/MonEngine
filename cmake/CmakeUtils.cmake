# The build rule runs this file directly with cmake -P.
if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    if(NOT SKIP_COPY)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SOURCE_DIR}" "${DESTINATION_DIR}"
            COMMAND_ERROR_IS_FATAL ANY
        )
    endif()

    file(TOUCH "${STAMP_FILE}")
    return()
endif()

function(copy_runtime_data target source_folder data_set)
    if(NOT EXISTS "${source_folder}")
        message(FATAL_ERROR "Source folder does not exist: ${source_folder}")
    endif()

    file(GLOB_RECURSE data_files CONFIGURE_DEPENDS LIST_DIRECTORIES false "${source_folder}/*")
    set(stamp_file "${CMAKE_CURRENT_BINARY_DIR}/${target}_${data_set}_data_$<CONFIG>.stamp")
    set(copy_target "${target}_${data_set}_data")
    set(copy_script "${CMAKE_CURRENT_FUNCTION_LIST_FILE}")
    set(skip_copy "$<AND:$<BOOL:${MONDEV_DEVELOPMENT_DATA_DIR}>,$<CONFIG:Debug>>")

    add_custom_command(
        OUTPUT "${stamp_file}"
        COMMAND "${CMAKE_COMMAND}"
            "-DSKIP_COPY=${skip_copy}"
            "-DSOURCE_DIR=${source_folder}"
            "-DDESTINATION_DIR=${CMAKE_BINARY_DIR}/Data"
            "-DSTAMP_FILE=${stamp_file}"
            -P "${copy_script}"
        DEPENDS "${copy_script}" ${data_files}
        COMMENT "Preparing ${data_set} runtime data"
        VERBATIM
    )
    add_custom_target("${copy_target}" DEPENDS "${stamp_file}")
    add_dependencies("${target}" "${copy_target}")
endfunction()

function(set_target_folder_prop target_list destination_folder)
    foreach(target IN LISTS ${target_list})
        if(TARGET "${target}")
            set_property(TARGET "${target}" PROPERTY FOLDER "${destination_folder}")
        endif()
    endforeach()
endfunction()
