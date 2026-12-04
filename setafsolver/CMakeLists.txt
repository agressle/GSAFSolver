cmake_minimum_required (VERSION 3.9)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")
add_executable (solver "src/main.cpp" "header/main.hpp"  "src/datamodel/Argument.cpp" "src/datamodel/Clause.cpp" "header/parsing/Parser.hpp" "header/datamodel/Misc.hpp" "src/datamodel/Instance.cpp" "src/tools/Helper.cpp" "header/tools/Helper.hpp" "header/datamodel/Argument.hpp" "header/datamodel/Clause.hpp" "header/datamodel/Instance.hpp" "header/datamodel/Heuristics.hpp" "header/datamodel/Semantics.hpp"  "src/datamodel/Semantics.cpp" "src/datamodel/Heuristics.cpp" "header/Solver.hpp"  "header/tools/IDTrie.hpp" "header/tools/TimestampSet.hpp" "src/tools/IDTrie.cpp" "src/Solver.cpp")
set_property(TARGET solver PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
target_compile_definitions(solver PRIVATE SETAFSOLVER_VERSION="${PROJECT_VERSION}")
find_package(fmt REQUIRED)
target_link_libraries(solver -static fmt::fmt-header-only)