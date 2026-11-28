string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef run_id)
set(run "test-recordings/${run_id}")
file(MAKE_DIRECTORY "${run}")

foreach(sample IN ITEMS cautious-a cautious-b aggressive)
    string(REGEX REPLACE "-.*" "" policy "${sample}")
    set(directory "${run}/${sample}")
    set(recording "${directory}/episode-1.tsv")
    execute_process(COMMAND "${SANDBOX}" --headless --policy "${policy}"
        --seed 42 --ticks 3600 --record "${directory}"
        OUTPUT_VARIABLE outcome COMMAND_ERROR_IS_FATAL ANY)
    if(NOT outcome MATCHES "outcome=won")
        message(FATAL_ERROR "${sample} did not complete: ${outcome}")
    endif()
    execute_process(COMMAND "${SANDBOX}" --replay "${recording}"
        COMMAND_ERROR_IS_FATAL ANY)
endforeach()

set(cautious "${run}/cautious-a/episode-1.tsv")
file(SHA256 "${cautious}" first_hash)
file(SHA256 "${run}/cautious-b/episode-1.tsv" second_hash)
if(NOT first_hash STREQUAL second_hash)
    message(FATAL_ERROR "Same seed and controller produced different episode files")
endif()

file(READ "${cautious}" cautious_rows)
file(READ "${run}/aggressive/episode-1.tsv" aggressive_rows)
if(NOT cautious_rows MATCHES "\tranged\tranged\t")
    message(FATAL_ERROR "Cautious controller did not demonstrate ranged attacks")
endif()
if(NOT aggressive_rows MATCHES "\tmelee\tmelee\t")
    message(FATAL_ERROR "Aggressive controller did not demonstrate melee attacks")
endif()
if(cautious_rows MATCHES "\t(dodge|parry)\t" OR aggressive_rows MATCHES "\t(dodge|parry)\t")
    message(FATAL_ERROR "Spacing controllers must complete without timed defense inputs")
endif()

execute_process(COMMAND "${SANDBOX}" --headless --record "${run}/cautious-a"
    RESULT_VARIABLE duplicate_result ERROR_QUIET)
file(SHA256 "${cautious}" persistent_hash)
if(NOT duplicate_result EQUAL 1 OR NOT persistent_hash STREQUAL first_hash)
    message(FATAL_ERROR "Recording to an existing directory must fail and preserve the episode")
endif()

string(REGEX REPLACE "# end[^\n]*\n$" "" unfinished "${cautious_rows}")
file(WRITE "${run}/unfinished-native.tsv" "${unfinished}")
configure_file("${run}/unfinished-native.tsv" "${run}/unfinished.tsv" @ONLY NEWLINE_STYLE LF)
execute_process(COMMAND "${SANDBOX}" --replay "${run}/unfinished.tsv"
    RESULT_VARIABLE unfinished_result ERROR_VARIABLE unfinished_error)
if(NOT unfinished_result EQUAL 1 OR NOT unfinished_error MATCHES "missing episode ending")
    message(FATAL_ERROR "Incomplete recordings must fail replay")
endif()

file(WRITE "${run}/controller.tsv" "0\t0\tnone\n1\t0\tranged\n")
execute_process(COMMAND "${SANDBOX}" --policy-stdio --seed 42 --ticks 2 --record "${run}/external"
    INPUT_FILE "${run}/controller.tsv" OUTPUT_VARIABLE messages COMMAND_ERROR_IS_FATAL ANY)
if(NOT messages MATCHES "state\t0\t" OR NOT messages MATCHES "state\t1\t"
   OR NOT messages MATCHES "end\t2\t100\t100\tlimit")
    message(FATAL_ERROR "External controller must receive two states and the episode result")
endif()
execute_process(COMMAND "${SANDBOX}" --replay "${run}/external/episode-1.tsv"
    COMMAND_ERROR_IS_FATAL ANY)

string(REPEAT "-1\t0\tnone\n" 50 inset_inputs)
file(WRITE "${run}/inset-inputs.tsv" "${inset_inputs}")
execute_process(COMMAND "${SANDBOX}" --policy-stdio --movement-observation --layout inset --seed 42 --ticks 50 --record "${run}/inset"
    INPUT_FILE "${run}/inset-inputs.tsv" OUTPUT_VARIABLE inset_states COMMAND_ERROR_IS_FATAL ANY)
string(REGEX MATCH "state[^\n]*" initial "${inset_states}")
string(REGEX MATCHALL "\t" initial_delimiters "${initial}")
list(LENGTH initial_delimiters initial_fields)
if(NOT initial_fields EQUAL 25)
    message(FATAL_ERROR "Opt-in state must append eight movement values")
endif()
file(STRINGS "${run}/inset/episode-1.tsv" inset_header LIMIT_COUNT 1)
if(NOT inset_header STREQUAL "# sandbox-episode-v3\tseed=42\tcontroller=external\tlayout=inset")
    message(FATAL_ERROR "The inset layout must be captured in the replay header")
endif()
execute_process(COMMAND "${SANDBOX}" --replay "${run}/inset/episode-1.tsv"
    COMMAND_ERROR_IS_FATAL ANY)
