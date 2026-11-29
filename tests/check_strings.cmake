# Run fmi3sim on SimpleVariableTest with String and Binary inputs and check
# the quoted and hexadecimal representation of the recorded outputs.
execute_process(COMMAND ${SIMULATOR} -i ${INPUT} -s 0.01 -t 0.04 -o ${OUTPUT} ${FMU}
  RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "fmi3sim failed with ${result}")
endif()
file(READ ${OUTPUT} content)
foreach(expected
    ",\"x, \"\"quoted\"\"efgh\",\"ijkl\",0102AB,1CE6B6,BEEF\n"
    ",\"multi\nlineefgh\",\"ijkl\",\"\",\"\",BEEF\n")
  string(FIND "${content}" "${expected}" position)
  if(position LESS 0)
    message(FATAL_ERROR "Missing ${expected} in the output:\n${content}")
  endif()
endforeach()
