add_library(vanguard_planner_kingdom STATIC
	src/sight.cpp
	src/judgement.cpp
	src/intent.cpp
	src/kingdom.cpp
	src/foresight.cpp
)
target_include_directories(vanguard_planner_kingdom PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(vanguard_planner_kingdom PUBLIC vanguard_domain)
vanguard_configure_library(vanguard_planner_kingdom)
