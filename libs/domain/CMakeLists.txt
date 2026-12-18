add_library(vanguard_domain STATIC
	src/books.cpp
	src/bestiary.cpp
	src/outfit.cpp
	src/regroup.cpp
	src/passage.cpp
	src/retreat.cpp
	src/skill.cpp
)
target_include_directories(vanguard_domain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
vanguard_configure_library(vanguard_domain)
