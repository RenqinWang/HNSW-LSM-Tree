#include "kvstore.h"
#include <iostream>
#include <chrono>
#include <vector>
#include <string>
#include <random>
#include <algorithm>

// 生成随机字符串作为值
std::string generateRandomValue(size_t length) {
    const std::string charset = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::string result;
    result.resize(length);
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist(0, charset.size() - 1);
    
    for (size_t i = 0; i < length; ++i) {
        result[i] = charset[dist(gen)];
    }
    
    return result;
}

int main() {
    // 测试参数
    const int NUM_KEYS = 1024 * 16; // 16384 键值对
    const int VALUE_SIZE = 100;     // 值的大小（字节）
    
    // 初始化 KVStore
    std::string dir = "./data";
    KVStore store(dir);
    
    // 重置存储，确保干净的测试环境
    store.reset();
    
    // 生成测试数据
    std::cout << "生成 " << NUM_KEYS << " 个测试键值对..." << std::endl;
    std::vector<uint64_t> keys(NUM_KEYS);
    std::vector<std::string> values(NUM_KEYS);
    
    for (int i = 0; i < NUM_KEYS; ++i) {
        keys[i] = i;
        values[i] = generateRandomValue(VALUE_SIZE);
    }
    
    // 打乱键的顺序，模拟随机访问
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(keys.begin(), keys.end(), g);
    
    // 1. 测试 PUT 操作
    std::cout << "测试 PUT 操作..." << std::endl;
    auto start_put = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < NUM_KEYS; ++i) {
        store.put(keys[i], values[i]);
    }
    
    auto end_put = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed_put = end_put - start_put;
    double throughput_put = NUM_KEYS / elapsed_put.count();
    double latency_put = elapsed_put.count() * 1000 / NUM_KEYS; // 毫秒
    
    // 2. 测试 GET 操作
    std::cout << "测试 GET 操作..." << std::endl;
    // 再次打乱键的顺序
    std::shuffle(keys.begin(), keys.end(), g);
    
    auto start_get = std::chrono::high_resolution_clock::now();
    int found_count = 0;
    
    for (int i = 0; i < NUM_KEYS; ++i) {
        std::string result = store.get(keys[i]);
        if (!result.empty()) {
            found_count++;
        }
    }
    
    auto end_get = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed_get = end_get - start_get;
    double throughput_get = NUM_KEYS / elapsed_get.count();
    double latency_get = elapsed_get.count() * 1000 / NUM_KEYS; // 毫秒
    
    // 3. 测试 DEL 操作
    std::cout << "测试 DEL 操作..." << std::endl;
    // 再次打乱键的顺序
    std::shuffle(keys.begin(), keys.end(), g);
    
    auto start_del = std::chrono::high_resolution_clock::now();
    int deleted_count = 0;
    
    for (int i = 0; i < NUM_KEYS; ++i) {
        if (store.del(keys[i])) {
            deleted_count++;
        }
    }
    
    auto end_del = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed_del = end_del - start_del;
    double throughput_del = NUM_KEYS / elapsed_del.count();
    double latency_del = elapsed_del.count() * 1000 / NUM_KEYS; // 毫秒
    
    // 输出测试结果
    std::cout << "\n========== 性能测试结果 ==========\n";
    std::cout << "测试数据: " << NUM_KEYS << " 键值对，值大小: " << VALUE_SIZE << " 字节\n\n";
    
    std::cout << "PUT 操作:\n";
    std::cout << "  - 总时间: " << elapsed_put.count() << " 秒\n";
    std::cout << "  - 吞吐量: " << throughput_put << " 操作/秒\n";
    std::cout << "  - 平均时延: " << latency_put << " 毫秒\n\n";
    
    std::cout << "GET 操作:\n";
    std::cout << "  - 总时间: " << elapsed_get.count() << " 秒\n";
    std::cout << "  - 吞吐量: " << throughput_get << " 操作/秒\n";
    std::cout << "  - 平均时延: " << latency_get << " 毫秒\n";
    std::cout << "  - 找到的键值对: " << found_count << " / " << NUM_KEYS << "\n\n";
    
    std::cout << "DEL 操作:\n";
    std::cout << "  - 总时间: " << elapsed_del.count() << " 秒\n";
    std::cout << "  - 吞吐量: " << throughput_del << " 操作/秒\n";
    std::cout << "  - 平均时延: " << latency_del << " 毫秒\n";
    std::cout << "  - 成功删除的键值对: " << deleted_count << " / " << NUM_KEYS << "\n";
    
    return 0;
}