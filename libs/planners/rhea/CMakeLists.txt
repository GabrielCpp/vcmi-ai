add_library(vanguard_planner_rhea STATIC
	src/profile.cpp
	src/model.cpp
	src/rhea.cpp
)

target_include_directories(vanguard_planner_rhea PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(vanguard_planner_rhea PUBLIC
	vanguard_domain
	vanguard_sim
	vanguard_bridge
)

vanguard_configure_library(vanguard_planner_rhea)
