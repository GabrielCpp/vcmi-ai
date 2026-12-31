add_library(vanguard_planner_flow STATIC
	src/knapsack.cpp
	src/network_flow.cpp
	src/flow.cpp
)

target_include_directories(vanguard_planner_flow
	PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(vanguard_planner_flow
	PUBLIC
		vanguard_domain
		vanguard_sim
		vanguard_bridge
)

target_compile_features(vanguard_planner_flow PUBLIC cxx_std_20)
set_target_properties(vanguard_planner_flow PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF)
target_compile_options(vanguard_planner_flow PRIVATE -Wall -Wextra -Werror)
