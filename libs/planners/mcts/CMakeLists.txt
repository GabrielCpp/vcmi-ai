add_library(vanguard_planner_mcts STATIC
	src/mcts.cpp
)
set_target_properties(vanguard_planner_mcts PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(vanguard_planner_mcts PUBLIC include)
target_link_libraries(vanguard_planner_mcts PUBLIC
	vanguard_domain
	vanguard_sim
	vanguard_bridge
)
target_compile_options(vanguard_planner_mcts PRIVATE -Wall -Wextra -Werror)
