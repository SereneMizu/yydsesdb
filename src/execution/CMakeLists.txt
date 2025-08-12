set(SOURCES execution_manager.cpp 
    executor_index_nestedloop_join.h)
add_library(execution STATIC ${SOURCES})

target_link_libraries(execution system record transaction planner)