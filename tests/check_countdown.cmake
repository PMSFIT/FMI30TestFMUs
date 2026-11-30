# Run fmi3sim on CountdownPartitionTest and check that Partition1Clock and
# Partition2Clock are active exactly at the times EXPECTED1 and EXPECTED2, i.e.
# that Partition2Clock is activated when the countdown started by the last
# activation of Partition1Clock expires, without any warnings or errors.
# Partition2Output must have the values OUTPUT2 at the ticks of Partition2Clock.
separate_arguments(args UNIX_COMMAND "${ARGS}")
execute_process(COMMAND ${SIMULATOR} ${args} -i ${INPUT} -o ${OUTPUT} ${FMU}
  RESULT_VARIABLE result OUTPUT_VARIABLE log ERROR_VARIABLE log)
if(NOT result EQUAL 0 OR log MATCHES "Warning|Error")
  message(FATAL_ERROR "fmi3sim failed with ${result}:\n${log}")
endif()
file(STRINGS ${OUTPUT} lines)
list(GET lines 0 header)
if(NOT header MATCHES ",Partition2Output,Partition1Clock,Partition2Clock$")
  message(FATAL_ERROR "Unexpected header ${header}")
endif()
set(partition1)
set(partition2)
set(output2)
foreach(line IN LISTS lines)
  if(line MATCHES "^([0-9.e+-]+),.*,([^,]+),([01]),([01])$")
    if(CMAKE_MATCH_3)
      list(APPEND partition1 ${CMAKE_MATCH_1})
    endif()
    if(CMAKE_MATCH_4)
      list(APPEND partition2 ${CMAKE_MATCH_1})
      list(APPEND output2 ${CMAKE_MATCH_2})
    endif()
  endif()
endforeach()
if(NOT partition1 STREQUAL "${EXPECTED1}" OR NOT partition2 STREQUAL "${EXPECTED2}")
  message(FATAL_ERROR "Partition1Clock active at ${partition1} and Partition2Clock "
    "active at ${partition2} instead of ${EXPECTED1} and ${EXPECTED2}:\n${log}")
endif()
if(NOT output2 STREQUAL "${OUTPUT2}")
  message(FATAL_ERROR "Partition2Output is ${output2} at the ticks of Partition2Clock "
    "instead of ${OUTPUT2}:\n${log}")
endif()
