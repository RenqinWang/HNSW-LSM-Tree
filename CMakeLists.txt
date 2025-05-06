cmake_minimum_required(VERSION 3.10)
project(LSM_TREE)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 启用测试
#enable_testing()

# 首先添加子目录，确保所有依赖先构建
add_subdirectory(third_party/llama.cpp)
add_subdirectory(embedding)

# 公共源文件列表
set(COMMON_SOURCES
        kvstore.cc
        skiplist.cpp
        sstable.cpp
        bloom.cpp
        sstablehead.cpp
        hnsw.cc
        storage/svtable.cpp
)

# 公共头文件
set(COMMON_HEADERS
        kvstore_api.h
        kvstore.h
        skiplist.h
        sstable.h
        bloom.h
        MurmurHash3.h
        utils.h
        test.h
        sstablehead.h
        hnsw.h
        mytimer.h
        storage/svtable.h
)

# # 添加可执行文件
# add_executable(correctness correctness.cc ${COMMON_SOURCES} ${COMMON_HEADERS})
# add_executable(persistence persistence.cc ${COMMON_SOURCES} ${COMMON_HEADERS})

# # 设置包含目录
# target_include_directories(correctness PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# target_include_directories(persistence PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# # 链接embedding库和llama.cpp库
# target_link_libraries(correctness PRIVATE embedding llama)
# target_link_libraries(persistence PRIVATE embedding llama)

# 最后添加test子目录
add_subdirectory(test)