add_library(vanguard_sim STATIC
	src/army.cpp
	src/start.cpp
	src/odds.cpp
	src/growth.cpp
	src/atlas.cpp
	src/position.cpp
	src/rivalry.cpp
	src/sightings.cpp
	src/threat.cpp
	src/hazard.cpp
	src/rulebook.cpp
	src/morning.cpp
	src/beyond.cpp
	src/land.cpp
	src/campaign.cpp
	src/worth.cpp
	src/loan.cpp
	src/legs.cpp
)
target_include_directories(vanguard_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(vanguard_sim PUBLIC vanguard_domain)
vanguard_configure_library(vanguard_sim)
