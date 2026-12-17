add_library(vcmi_telemetry STATIC
	StdInc.cpp
	BattleLog.cpp
	Config.cpp
	Keepsake.cpp
)
set_target_properties(vcmi_telemetry PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(vcmi_telemetry PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(vcmi_telemetry PUBLIC vcmi)
