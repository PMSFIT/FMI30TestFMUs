foreach(model ClockedPartitionTest TriggeredPartitionTest CountdownPartitionTest EventCoSimTest)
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

if(WITH_SIMULATOR)
  # Run fmi3sim with step sizes that place events on, and inside, communication steps.
  foreach(model BasicCoSimTest EventCoSimTest ClockedPartitionTest TriggeredPartitionTest
      CountdownPartitionTest)
    set(fmu ${CMAKE_BINARY_DIR}/${model}/${model}.fmu)
    set(input)
    if(model MATCHES "^(Triggered|Countdown)PartitionTest$")
      set(input -i ${CMAKE_CURRENT_SOURCE_DIR}/triggers.csv)
    endif()
    if(model STREQUAL "BasicCoSimTest")
      set(modes basic)
    elseif(model STREQUAL "EventCoSimTest")
      set(modes basic event early)
    else()
      set(modes event early)
    endif()
    foreach(mode IN LISTS modes)
      if(mode STREQUAL "early")
        set(args -m event -e)
      else()
        set(args -m ${mode})
      endif()
      foreach(step 0.02 0.03 0.05)
        set(name ${model}Sim-${mode}-${step})
        add_test(NAME ${name}
          COMMAND fmi3sim ${args} -s ${step} -t 0.3 ${input}
            -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.csv ${fmu})
        set_tests_properties(${name} PROPERTIES FAIL_REGULAR_EXPRESSION "Error")
      endforeach()
    endforeach()
  endforeach()

  add_test(NAME SimpleVariableTestSim-strings
    COMMAND ${CMAKE_COMMAND} -DSIMULATOR=$<TARGET_FILE:fmi3sim>
      -DFMU=${CMAKE_BINARY_DIR}/SimpleVariableTest/SimpleVariableTest.fmu
      -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/strings.csv
      -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/SimpleVariableTestSim-strings.csv
      -P ${CMAKE_CURRENT_SOURCE_DIR}/check_strings.cmake)

  add_test(NAME SimpleArrayTestSim-binary
    COMMAND ${CMAKE_COMMAND} -DSIMULATOR=$<TARGET_FILE:fmi3sim>
      -DFMU=${CMAKE_BINARY_DIR}/SimpleArrayTest/SimpleArrayTest.fmu
      -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/binary_array.csv
      -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/SimpleArrayTestSim-binary.csv
      -P ${CMAKE_CURRENT_SOURCE_DIR}/check_binary_array.cmake)

  # Check the activation times of the countdown clock, including a restart of
  # the countdown, also with steps that do not hit them.
  foreach(mode event early evaluate)
    if(mode STREQUAL "early")
      set(args "-m event -e")
    elseif(mode STREQUAL "evaluate")
      set(args "-m event -E")
    else()
      set(args "-m event")
    endif()
    foreach(step 0.02 0.03 0.05)
      set(name CountdownPartitionTestSim-countdown-${mode}-${step})
      add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DSIMULATOR=$<TARGET_FILE:fmi3sim>
          "-DARGS=${args} -s ${step} -t 0.3"
          "-DEXPECTED1=0.04;0.05;0.13" "-DEXPECTED2=0.07;0.15" "-DOUTPUT2=4;5"
          -DFMU=${CMAKE_BINARY_DIR}/CountdownPartitionTest/CountdownPartitionTest.fmu
          -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/countdown.csv
          -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${name}.csv
          -P ${CMAKE_CURRENT_SOURCE_DIR}/check_countdown.cmake)
    endforeach()
  endforeach()

  # A countdown shorter than the tolerance derived from the step size must
  # still expire in a later event mode, after a correspondingly short step.
  add_test(NAME CountdownPartitionTestSim-countdown-short
    COMMAND ${CMAKE_COMMAND} -DSIMULATOR=$<TARGET_FILE:fmi3sim>
      "-DARGS=-m event -s 20000 -t 40000"
      -DEXPECTED1=20000 -DEXPECTED2=20000.02 -DOUTPUT2=3
      -DFMU=${CMAKE_BINARY_DIR}/CountdownPartitionTest/CountdownPartitionTest.fmu
      -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/countdown_short.csv
      -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/CountdownPartitionTestSim-countdown-short.csv
      -P ${CMAKE_CURRENT_SOURCE_DIR}/check_countdown.cmake)

  # A communication point just before the expiry, within the tolerance, must
  # not activate the countdown clock prematurely.
  add_test(NAME CountdownPartitionTestSim-countdown-before-expiry
    COMMAND ${CMAKE_COMMAND} -DSIMULATOR=$<TARGET_FILE:fmi3sim>
      "-DARGS=-m event -s 0.05 -t 0.1"
      -DEXPECTED1=0.04 -DEXPECTED2=0.06 -DOUTPUT2=3
      -DFMU=${CMAKE_BINARY_DIR}/CountdownPartitionTest/CountdownPartitionTest.fmu
      -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/countdown_before_expiry.csv
      -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/CountdownPartitionTestSim-countdown-before-expiry.csv
      -P ${CMAKE_CURRENT_SOURCE_DIR}/check_countdown.cmake)
endif()
