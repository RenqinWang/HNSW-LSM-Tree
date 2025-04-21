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
    ${PARENT_DIR}/mymap.cc
)

# 设置包含目录
target_include_directories(E2E_test PRIVATE ${PARENT_DIR})

# 链接embedding和llama库
target_link_libraries(E2E_test PRIVATE embedding llama)

# 测试命令
#add_test(NAME E2E_test COMMAND E2E_test)
