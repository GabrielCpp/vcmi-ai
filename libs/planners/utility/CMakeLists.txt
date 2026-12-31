add_library(vanguard_planner_utility STATIC
	src/curves.cpp
	src/profiles.cpp
	src/utility.cpp
)

target_include_directories(vanguard_planner_utility PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(vanguard_planner_utility PUBLIC
	vanguard_domain
	vanguard_sim
	vanguard_bridge
)

vanguard_configure_library(vanguard_planner_utility)
