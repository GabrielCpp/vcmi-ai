add_library(vanguard_planner_random STATIC
	src/random.cpp
)

target_include_directories(vanguard_planner_random PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(vanguard_planner_random PUBLIC
	vanguard_domain
)

vanguard_configure_library(vanguard_planner_random)
