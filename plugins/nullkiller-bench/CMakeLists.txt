get_target_property(NULLKILLER_DIR Nullkiller2 SOURCE_DIR)
get_target_property(NULLKILLER_SOURCES Nullkiller2 SOURCES)
list(FILTER NULLKILLER_SOURCES EXCLUDE REGEX "(^|/)(main|StdInc|Settings)\\.cpp$")
list(FILTER NULLKILLER_SOURCES INCLUDE REGEX "\\.cpp$")
list(TRANSFORM NULLKILLER_SOURCES PREPEND "${NULLKILLER_DIR}/")

add_library(NullkillerBenchCore OBJECT ${NULLKILLER_SOURCES} Tuning.cpp)
set_target_properties(NullkillerBenchCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(NullkillerBenchCore PUBLIC ${NULLKILLER_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(NullkillerBenchCore PUBLIC vcmi vcmi_telemetry fuzzylite::fuzzylite TBB::tbb)

add_library(NullkillerBench SHARED
	main.cpp
	StdInc.cpp
	Seasoned.cpp
	Seasoned.h
)
install(TARGETS NullkillerBench RUNTIME DESTINATION ${AI_LIB_DIR} LIBRARY DESTINATION ${AI_LIB_DIR})

target_include_directories(NullkillerBench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR})
target_link_libraries(NullkillerBench PRIVATE vcmi vcmi_telemetry NullkillerBenchCore TBB::tbb)

vcmi_set_output_dir(NullkillerBench "AI")
enable_pch(NullkillerBench)
