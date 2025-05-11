#include "kvstore.h"
#include <fstream>
#include <vector>
#include <iostream>
#include <string>
#include <random>
#include <chrono>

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

// 加载向量数据
std::vector<std::vector<float>> load_embeddings(std::string filename) {
  std::ifstream file(filename);
  std::string line;
  std::vector<std::vector<float>> embeddings;
  
  while (std::getline(file, line)) {
    std::vector<float> embedding;
    
    // 去掉前后的方括号
    line = line.substr(1, line.length() - 2);
    
    // 解析向量值
    size_t pos = 0;
    std::string token;
    while ((pos = line.find(",")) != std::string::npos) {
      token = line.substr(0, pos);
      embedding.push_back(std::stof(token));
      line.erase(0, pos + 1);
    }
    // 添加最后一个值
    if (!line.empty()) {
      embedding.push_back(std::stof(line));
    }
    
    embeddings.push_back(embedding);
  }
  
  return embeddings;
}

int main() {
  // 初始化KVStore
  KVStore store("data/");
  store.reset();
  
  std::cout << "Loading text data from cleaned_text_100k.txt..." << std::endl;
  std::vector<std::string> text = load_text("data/cleaned_text_100k.txt");
  
  std::cout << "Loading embedding data from embedding_100k.txt..." << std::endl;
  std::vector<std::vector<float>> embeddings = load_embeddings("data/embedding_100k.txt");
  
  if (text.size() != embeddings.size()) {
    std::cerr << "Error: Text and embedding sizes don't match!" << std::endl;
    std::cerr << "Text size: " << text.size() << ", Embedding size: " << embeddings.size() << std::endl;
    return 1;
  }
  
  std::cout << "Successfully loaded " << text.size() << " text entries and " 
            << embeddings.size() << " embedding vectors" << std::endl;
  
  // 将所有100k样本插入KVStore
  std::cout << "Inserting all 100k samples into the KVStore..." << std::endl;
  auto start_time = std::chrono::steady_clock::now();
  
  for (int i = 0; i < 20000; i+=2) {
    // 将索引作为key，文本作为value，向量作为embedding
    store.put(i, text[i], embeddings[i]);
    
    if ((i + 1) % 10000 == 0) {
      auto current_time = std::chrono::steady_clock::now();
      auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(current_time - start_time).count();
      std::cout << "Inserted " << (i + 1) << " samples, time elapsed: " << elapsed << "s" << std::endl;
    }
  }
  
  std::cout << "All samples inserted successfully!" << std::endl;
  
  // 创建随机数生成器，用于随机选择100个样本作为查询
  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_int_distribution<> dist(0, text.size() / 2);
  
  // 选择100个随机索引
  std::vector<int> test_indices;
  for (int i = 0; i < 100; i++) {
    int idx = dist(gen) * 2;
    test_indices.push_back(idx);
  }
  
  // 保存测试集的索引，以便Phase2可以使用相同的数据
  std::ofstream index_file("data/test_indices.txt");
  for (int idx : test_indices) {
    index_file << idx << std::endl;
  }
  index_file.close();
  
  std::cout << "Performing KNN search for 100 random queries..." << std::endl;
  
  // 为每个查询执行search_knn_hnsw查询，并保存结果
  std::ofstream result_file("data/knn_results.txt");
  
  // 设置k值
  int k = 3;
  
  for (int i = 0; i < test_indices.size(); i++) {
    int idx = test_indices[i];
    std::string query_text = text[idx];
    
    // 查询HNSW索引
    std::vector<std::pair<std::uint64_t, std::string>> hnsw_result = 
        store.search_knn_hnsw(query_text, k);
    
    // 保存查询和结果到文件
    result_file << "QUERY " << i << " (index=" << idx << "): " << query_text << std::endl;
    result_file << "RESULTS:" << std::endl;
    
    for (int j = 0; j < hnsw_result.size(); j++) {
      result_file << "  " << j << ". key=" << hnsw_result[j].first 
                  << ", text=" << hnsw_result[j].second << std::endl;
    }
    result_file << "------------------------------" << std::endl;
    
    if ((i + 1) % 10 == 0) {
      std::cout << "Processed " << (i + 1) << " queries" << std::endl;
    }
  }
  
  result_file.close();
  
  std::cout << "Saving HNSW index to disk..." << std::endl;
  store.save_hnsw_index_to_disk("hnsw_data/");
  
  std::cout << "Phase 1 completed successfully" << std::endl;
  
  return 0;
}
