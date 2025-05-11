#include "kvstore.h"
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
#include <iomanip>
#include <map>
#include <unordered_map>
#include <sstream>
#include <algorithm>

// 加载文本数据
std::vector<std::string> load_text(std::string filename) {
  std::ifstream file(filename);
  std::string line;
  std::vector<std::string> text;
  while (std::getline(file, line)) {
    // 过滤掉空行
    // if (!line.empty()) {
       text.push_back(line);
    // }
  }
  return text;
}

// 加载测试索引
std::vector<int> load_indices(std::string filename) {
  std::ifstream file(filename);
  std::string line;
  std::vector<int> indices;
  while (std::getline(file, line)) {
    indices.push_back(std::stoi(line));
  }
  return indices;
}

// 加载保存的KNN查询结果
std::map<int, std::vector<std::pair<uint64_t, std::string>>> load_knn_results(std::string filename) {
  std::ifstream file(filename);
  std::string line;
  std::map<int, std::vector<std::pair<uint64_t, std::string>>> results;
  
  int current_query_id = -1;
  while (std::getline(file, line)) {
    // 解析查询行
    if (line.find("QUERY ") == 0) {
      // 提取查询ID
      size_t id_start = line.find(" ") + 1;
      size_t id_end = line.find(" ", id_start);
      current_query_id = std::stoi(line.substr(id_start, id_end - id_start));
      
      // 初始化该查询的结果列表
      results[current_query_id] = std::vector<std::pair<uint64_t, std::string>>();
    }
    // 解析结果行
    else if (line.find("  ") == 0 && current_query_id != -1) {
      // 提取key
      size_t key_start = line.find("key=") + 4;
      size_t key_end = line.find(",", key_start);
      uint64_t key = std::stoull(line.substr(key_start, key_end - key_start));
      
      // 提取text
      size_t text_start = line.find("text=") + 5;
      std::string text = line.substr(text_start);
      
      // 添加到当前查询的结果列表
      results[current_query_id].push_back(std::make_pair(key, text));
    }
  }
  
  return results;
}

// 比较两个结果集，key不同但内容相同也算正确
bool compare_results(const std::vector<std::pair<uint64_t, std::string>>& result1,
                    const std::vector<std::pair<uint64_t, std::string>>& result2) {
  if (result1.size() != result2.size()) {
    return false;
  }
  
  std::vector<std::string> texts1, texts2;
  for (const auto& pair : result1) {
    texts1.push_back(pair.second);
  }
  for (const auto& pair : result2) {
    texts2.push_back(pair.second);
  }
  
  // 排序后比较，考虑顺序可能不同的情况
  //std::sort(texts1.begin(), texts1.end());
  //std::sort(texts2.begin(), texts2.end());
  
  return texts1 == texts2;
}

int main() {
  // 初始化KVStore
  KVStore store("data/");
  
  std::cout << "Loading embedding from disk..." << std::endl;
  store.load_embedding_from_disk("embedding_data/");
  
  std::cout << "Loading HNSW index from disk..." << std::endl;
  store.load_hnsw_index_from_disk("hnsw_data/");
  
  // 加载原始文本数据
  std::cout << "Loading original text data..." << std::endl;
  std::vector<std::string> text = load_text("data/cleaned_text_100k.txt");
  
  // 加载测试索引
  std::cout << "Loading test indices..." << std::endl;
  std::vector<int> test_indices = load_indices("data/test_indices.txt");
  
  if (test_indices.empty()) {
    std::cerr << "Error: No test indices found!" << std::endl;
    return 1;
  }
  
  // 加载Phase1保存的KNN查询结果
  std::cout << "Loading saved KNN results..." << std::endl;
  std::map<int, std::vector<std::pair<uint64_t, std::string>>> saved_results = 
      load_knn_results("data/knn_results.txt");
  
  std::cout << "Testing with " << test_indices.size() << " samples..." << std::endl;
  
  // 设置测试参数
  int k = 3; // 搜索返回的最近邻数量
  int pass_count = 0;
  int total_tests = test_indices.size();
  
  // 对每个测试样本进行测试
  for (int i = 0; i < test_indices.size(); i++) {
    int idx = test_indices[i];
    std::string query_text = text[idx];
    
    // 使用HNSW索引实时执行搜索
    std::vector<std::pair<std::uint64_t, std::string>> current_result =
        store.search_knn_hnsw(query_text, k);
    
    // 获取保存的结果
    auto saved_result = saved_results[i];
    
    // 比较结果
    bool match = compare_results(current_result, saved_result);
    
    if (match) {
      pass_count++;
    } else {
      std::cout << "Error: Results don't match for query " << i << std::endl;
      
      std::cout << "  Saved results:" << std::endl;
      for (const auto& pair : saved_result) {
        std::cout << "    key=" << pair.first << std::endl;
      }
      
      std::cout << "  Current results:" << std::endl;
      for (const auto& pair : current_result) {
        std::cout << "    key=" << pair.first << std::endl;
      }
    }
    
    // 每10个样本打印一次进度
    if ((i + 1) % 10 == 0 || i == test_indices.size() - 1) {
      std::cout << "Tested " << (i + 1) << "/" << test_indices.size() << " samples" << std::endl;
    }
  }
  
  // 计算通过率
  double accept_rate = (double)pass_count / total_tests;
  
  std::cout << std::fixed << std::setprecision(4);
  std::cout << "Acceptance rate: " << accept_rate << " (" << pass_count << "/" << total_tests << ")" << std::endl;
  
  if (accept_rate == 1.0) {
    std::cout << "All tests passed! 恭喜！" << std::endl;
  } else {
    std::cout << "Some tests failed. 请检查HNSW索引的持久化和加载实现。" << std::endl;
  }
  
  return 0;
}
