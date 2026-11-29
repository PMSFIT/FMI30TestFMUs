foreach(model ClockedPartitionTest TriggeredPartitionTest EventCoSimTest)
  add_executable(${model}DiscreteStates discrete_states.c)
  target_link_libraries(${model}DiscreteStates PRIVATE ${model}BCS)
  target_compile_definitions(${model}DiscreteStates PRIVATE TEST_${model})
  if(WIN32)
    add_custom_command(TARGET ${model}DiscreteStates POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:${model}BCS> $<TARGET_FILE_DIR:${model}DiscreteStates>)
  endif()
  add_test(NAME ${model}DiscreteStates COMMAND ${model}DiscreteStates)
endforeach()
