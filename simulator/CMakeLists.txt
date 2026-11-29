cmake_minimum_required(VERSION 3.10)
project(FMI30TestSimulator C)

set(SIMULATOR_NAME "fmi3sim")

add_executable(${SIMULATOR_NAME}
	main.c
	master.c
	fmu.c
	xml.c
	zip.c
	util.c)

target_include_directories(${SIMULATOR_NAME} PRIVATE
	"${FMI30TestFMUs_SOURCE_DIR}/fmi-standard/headers")

target_compile_definitions(${SIMULATOR_NAME} PRIVATE "FMI3SIM_NAME=\"${SIMULATOR_NAME}\"")

if(MSVC)
	# The simulator uses the portable C library functions on purpose, so that
	# the same sources build with every supported compiler
	target_compile_definitions(${SIMULATOR_NAME} PRIVATE "_CRT_SECURE_NO_WARNINGS")
endif()

if(UNIX)
	target_link_libraries(${SIMULATOR_NAME} ${CMAKE_DL_LIBS} m)
endif()
