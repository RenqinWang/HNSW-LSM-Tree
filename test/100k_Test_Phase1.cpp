#include "kvstore.h"
#include <fstream>
#include <vector>
#include <iostream>
#include <string>
#include <random>
#include <chrono>

extern const int THREAD_NUM;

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
  int index = 0;
  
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
  KVStore store("data/", false);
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

  const int SIZE = text.size();
  
  // 将所有100k样本插入KVStore
  std::cout << "Inserting all 100k samples into the KVStore..." << std::endl;
  auto start_time = std::chrono::steady_clock::now();
  
  for (int j  = 0; j < 1; j++) {
    for (int i = 0; i < SIZE; i+=2) {
      // 将索引作为key，文本作为value，向量作为embedding
      store.put(i + j * 100000, text[i], embeddings[i]);
      
      // if ((i + j * 100000) % 10000 == 0) {
      //   auto current_time = std::chrono::steady_clock::now();
      //   auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(current_time - start_time).count();
      //   std::cout << "Inserted " << (i + j * 100000)/ 2 << " samples, time elapsed: " << elapsed << "s" << std::endl;
      // }
    }
  }
  

  auto finish_time = std::chrono::steady_clock::now();
  
  std::cout << "All samples inserted successfully!" << std::endl;
  // std::cout << "[PUT TIME]: " << std::chrono::duration_cast<std::chrono::seconds>(finish_time - start_time).count() 
  //           << "s" << std::endl;
  
  
  // KNN 测试
  double seq_time = 0;
  double par_time = 0;
  std::vector<std::pair<std::uint64_t, std::string>> seq_results;
  std::vector<std::pair<std::uint64_t, std::string>> par_results;

  int k = 5;
  std::cout << "\n===== KNN Search 测试 =====" << std::endl;

  auto results_seq = store.search_knn(text[2], k, &seq_time);
  auto results_par = store.search_knn_parallel(text[2], k, &par_time);
  for (int j = 0; j < k; j++) {
    if (results_seq[j].first != results_par[j].first) {
      std::cout << "[test failed" << j << "]: expected " << results_seq[j].first << " but get " << results_par[j].first << std::endl;
      std::cout << "string_seq: " << results_seq[j].second << std::endl;
      std::cout << "string_par: " << results_par[j].second << std::endl;
    }
  }
  std::cout << "seq_time: " << seq_time << std::endl;

  std::cout << "par_time: " << par_time << std::endl;

  std::cout << "线程数: " << THREAD_NUM << std::endl;

  std::cout << "加速比: " << seq_time / par_time << std::endl;
  
  return 0;
}
