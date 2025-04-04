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
    const int NUM_KEYS = 1024 * 1; // 16384 键值对
    const int VALUE_SIZE = 100;     // 值的大小（字节）
    const int INTERVAL = 2048;      // 每插入多少个键值对记录一次时间
    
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
    //std::shuffle(keys.begin(), keys.end(), g);
    
    // 1. 测试 PUT 操作
    std::cout << "测试 PUT 操作..." << std::endl;
    auto start_put_total = std::chrono::high_resolution_clock::now();
    auto interval_start = start_put_total;
    
    std::vector<double> interval_throughputs;
    std::vector<double> interval_latencies;
    
    for (int i = 0; i < NUM_KEYS; ++i) {
        store.put(keys[i], values[i]);
        
        // 每插入INTERVAL个键值对记录一次时间
        if ((i + 1) % INTERVAL == 0 || i == NUM_KEYS - 1) {
            auto interval_end = std::chrono::high_resolution_clock::now();
            std::chrono::duration<double> interval_elapsed = interval_end - interval_start;
            
            int keys_in_interval = (i % INTERVAL == NUM_KEYS - 1) ? 
                                   (i % INTERVAL) + 1 : INTERVAL;
            
            double interval_throughput = keys_in_interval / interval_elapsed.count();
            double interval_latency = interval_elapsed.count() * 1000 / keys_in_interval;
            
            interval_throughputs.push_back(interval_throughput);
            interval_latencies.push_back(interval_latency);
            
            std::cout << "  - 区间 " << (i + 1) / INTERVAL << " (键 " << (i + 1 - INTERVAL) + 1 
                      << "-" << i + 1 << "): 吞吐量 " << interval_throughput 
                      << " 操作/秒, 时延 " << interval_latency << " 毫秒" << std::endl;
            
            interval_start = interval_end;
        }
    }
    
    auto end_put_total = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed_put_total = end_put_total - start_put_total;
    double throughput_put_total = NUM_KEYS / elapsed_put_total.count();
    double latency_put_total = elapsed_put_total.count() * 1000 / NUM_KEYS; // 毫秒
    
    // 2. 测试 GET 操作
    std::cout << "测试 GET 操作..." << std::endl;
    // 再次打乱键的顺序
    //std::shuffle(keys.begin(), keys.end(), g);
    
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
    //std::shuffle(keys.begin(), keys.end(), g);
    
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
    std::cout << "  - 总时间: " << elapsed_put_total.count() << " 秒\n";
    std::cout << "  - 总吞吐量: " << throughput_put_total << " 操作/秒\n";
    std::cout << "  - 总平均时延: " << latency_put_total << " 毫秒\n\n";
    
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

    store.reset();
    
    return 0;
}