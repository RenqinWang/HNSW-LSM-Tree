# 获取父目录的公共源文件和头文件
set(PARENT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

# 创建E2E测试可执行文件
add_executable(E2E_test 
    E2E_test.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

add_executable(Vector_Persistent_Test_Phase1 
    Vector_Persistent_Test_Phase1.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

add_executable(Vector_Persistent_Test_Phase2 
    Vector_Persistent_Test_Phase2.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)



# 设置包含目录
target_include_directories(E2E_test PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_include_directories(Vector_Persistent_Test_Phase1 PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_include_directories(Vector_Persistent_Test_Phase2 PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

# 链接embedding和llama库
target_link_libraries(E2E_test PRIVATE embedding llama)
target_link_libraries(Vector_Persistent_Test_Phase1 PRIVATE embedding llama)
target_link_libraries(Vector_Persistent_Test_Phase2 PRIVATE embedding llama)

add_executable(HNSW_Delete_Test 
    HNSW_Delete_Test.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

target_include_directories(HNSW_Delete_Test PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_link_libraries(HNSW_Delete_Test PRIVATE embedding llama)


add_executable(HNSW_Persistent_Test_Phase1 
    HNSW_Persistent_Test_Phase1.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

target_include_directories(HNSW_Persistent_Test_Phase1 PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_link_libraries(HNSW_Persistent_Test_Phase1 PRIVATE embedding llama)


add_executable(HNSW_Persistent_Test_Phase2 
    HNSW_Persistent_Test_Phase2.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

target_include_directories(HNSW_Persistent_Test_Phase2 PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_link_libraries(HNSW_Persistent_Test_Phase2 PRIVATE embedding llama)


add_executable(100k_Test_Phase1 
    100k_Test_Phase1.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

target_include_directories(100k_Test_Phase1 PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_link_libraries(100k_Test_Phase1 PRIVATE embedding llama)

add_executable(100k_Test_Phase2 
    100k_Test_Phase2.cpp
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)

target_include_directories(100k_Test_Phase2 PRIVATE 
    ${PARENT_DIR}
    # ${PARENT_DIR}/third_party/llama.cpp
    # ${PARENT_DIR}/third_party/llama.cpp/common
)

target_link_libraries(100k_Test_Phase2 PRIVATE embedding llama)

# persistence test
add_executable(persistence 
    persistence.cc
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)
target_include_directories(persistence PRIVATE 
    ${PARENT_DIR}
)
target_link_libraries(persistence PRIVATE embedding llama)


# correctness test
add_executable(correctness 
    correctness.cc
    ${PARENT_DIR}/kvstore.cc
    ${PARENT_DIR}/skiplist.cpp
    ${PARENT_DIR}/sstable.cpp
    ${PARENT_DIR}/bloom.cpp
    ${PARENT_DIR}/sstablehead.cpp
    ${PARENT_DIR}/hnsw.cc
    ${PARENT_DIR}/storage/svtable.cpp
)
target_include_directories(correctness PRIVATE 
    ${PARENT_DIR}
)
target_link_libraries(correctness PRIVATE embedding llama)