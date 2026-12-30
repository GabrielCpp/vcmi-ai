add_library(vanguard_planner_wave STATIC
	src/wave.cpp
)

target_include_directories(vanguard_planner_wave PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(vanguard_planner_wave PUBLIC
	vanguard_domain
	vanguard_sim
	vanguard_bridge
)

vanguard_configure_library(vanguard_planner_wave)
