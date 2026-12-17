add_library(vanguard_planner_bred STATIC
	src/breeder.cpp
	src/objective.cpp
	src/campaigner.cpp
)
target_include_directories(vanguard_planner_bred PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(vanguard_planner_bred PUBLIC vanguard_domain vanguard_sim vanguard_bridge)
vanguard_configure_library(vanguard_planner_bred)
