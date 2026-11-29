# Run fmi3sim on SimpleArrayTest with Binary array inputs and check the
# element-wise copy and XOR (with the tunable parameter 1DE4) outputs.
execute_process(COMMAND ${SIMULATOR} -i ${INPUT} -s 0.01 -t 0.04 -o ${OUTPUT} ${FMU}
  RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "fmi3sim failed with ${result}")
endif()
file(READ ${OUTPUT} content)
foreach(expected
    ",0102AB,\"\",\"\",\"\",\"\",FFFF0000,1CE6B6,\"\",\"\",\"\",\"\",E21B1DE4,BEEF,BEEF,BEEF,BEEF,BEEF,BEEF\n"
    ",\"\",\"\",\"\",A5,\"\",\"\",\"\",\"\",\"\",B8,\"\",\"\",BEEF,BEEF,BEEF,BEEF,BEEF,BEEF\n")
  string(FIND "${content}" "${expected}" position)
  if(position LESS 0)
    message(FATAL_ERROR "Missing ${expected} in the output:\n${content}")
  endif()
endforeach()
