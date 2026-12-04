set(commit "unknown")
if(BG2E_GIT_EXECUTABLE AND EXISTS "${BG2E_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${BG2E_GIT_EXECUTABLE}" rev-parse --verify HEAD
        WORKING_DIRECTORY "${BG2E_SOURCE_DIR}"
        RESULT_VARIABLE git_result
        OUTPUT_VARIABLE git_commit
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(git_result STREQUAL "0" AND git_commit MATCHES "^[0-9a-f]+$")
        set(commit "${git_commit}")
    endif()
endif()

configure_file("${CMAKE_CURRENT_LIST_DIR}/GitCommit.hpp.in" "${BG2E_COMMIT_HEADER}" @ONLY)
