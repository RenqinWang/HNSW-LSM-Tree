#pragma once

#ifndef LSM_KV_SVTABLE_H
#define LSM_KV_SVTABLE_H

#include <string>
#include <vector>
#include <fstream>
#include <cstdint>
#include <map>

class SVTable {
private:
    std::string filename_;
    uint64_t dimension_;
    std::fstream file_;

public:
    SVTable(const std::string& filename = "./embedding_data/vectors.bin", uint64_t dimension = 768);
    ~SVTable();

    // 写入一个key-vector对到文件
    void putFile(std::map<uint64_t, std::vector<float>>* buf);
    
    // 从文件中读取指定key对应的vector
    std::vector<float> get(uint64_t key);
    
    // 获取向量维度
    uint64_t getDimension() const { return dimension_; }
};

#endif
