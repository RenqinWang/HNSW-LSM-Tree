#include "svtable.h"
#include <stdexcept>
#include <iostream>
#include "../utils.h"

SVTable::SVTable(const std::string& filename, uint64_t dimension) 
    : filename_(filename), dimension_(dimension) {
    // 打开文件，如果不存在则创建
    file_.open(filename_, std::ios::binary | std::ios::in | std::ios::out);
    if (!file_) {
        // 如果文件不存在，创建新文件并写入header
        file_.clear();
        file_.open(filename_, std::ios::binary | std::ios::out);
        if (!file_) {
            // 检查目录是否存在，如果不存在则尝试创建
            size_t last_slash = filename_.find_last_of('/');
            if (last_slash != std::string::npos) {
                std::string dir = filename_.substr(0, last_slash);
                if (!utils::dirExists(dir)) {
                    utils::mkdir(dir.c_str());
                }
                // 再次尝试打开文件
                file_.clear();
                file_.open(filename_, std::ios::binary | std::ios::out);
                if (!file_) {
                    throw std::runtime_error("无法创建embedding vector文件: " + filename_);
                }
            }
        }
        // 写入维度信息到文件头
        file_.write(reinterpret_cast<const char*>(&dimension_), sizeof(dimension_));
        file_.flush();
        file_.close();
        file_.open(filename_, std::ios::binary | std::ios::in | std::ios::out);
    } else {
        // 如果文件存在，读取header并验证维度
        uint64_t stored_dimension;
        file_.seekg(0, std::ios::beg);
        file_.read(reinterpret_cast<char*>(&stored_dimension), sizeof(stored_dimension));
        
        if (!file_.good()) {
            throw std::runtime_error("读取embedding vector文件头失败");
        }
        
        if (stored_dimension != dimension_) {
            throw std::runtime_error("Embedding维度不匹配: 期望 " + std::to_string(dimension_) + 
                                    ", 实际 " + std::to_string(stored_dimension));
        }
    }
}

SVTable::~SVTable() {
    if (file_.is_open()) {
        file_.close();
    }
}

void SVTable::putFile(std::map<uint64_t, std::vector<float>>* buf) {
    if (!file_.is_open() || !file_.good()) {
        // 尝试重新打开文件
        if (file_.is_open()) {
            file_.close();
        }
        
        file_.open(filename_, std::ios::binary | std::ios::in | std::ios::out);
        if (!file_) {
            throw std::runtime_error("无法打开embedding vector文件: " + filename_);
        }
    }
    
    if (buf == nullptr || buf->empty()) {
        // 如果buffer为空，不需要写入任何内容
        return;
    }
    
    // 将文件指针移动到末尾以追加数据
    file_.seekp(0, std::ios::end);
    
    // 遍历buffer中的所有key-vector对
    for (const auto& [key, vec] : *buf) {
        // 检查向量维度是否匹配
        if (vec.size() != dimension_) {
            std::cerr << "警告: Key " << key << " 的向量维度 (" << vec.size() 
                      << ") 与预期不符 (" << dimension_ << ")，跳过此向量" << std::endl;
            continue;
        }
        
        // 写入key (8字节)
        file_.write(reinterpret_cast<const char*>(&key), sizeof(key));
        if (!file_.good()) {
            throw std::runtime_error("写入key失败: " + std::to_string(key));
        }
        
        // 写入embedding vector (dimension_ * 4字节)
        file_.write(reinterpret_cast<const char*>(vec.data()), dimension_ * sizeof(float));
        if (!file_.good()) {
            throw std::runtime_error("写入embedding vector失败: Key=" + std::to_string(key));
        }
    }
    
    // 确保数据写入磁盘
    file_.flush();
    
    if (!file_.good()) {
        throw std::runtime_error("刷新文件缓冲区失败");
    }
}

std::vector<float> SVTable::get(uint64_t key) {
    if (!file_.is_open() || !file_.good()) {
        throw std::runtime_error("embedding vector文件未打开或已损坏");
    }
    
    // 跳过header (8字节)
    file_.seekg(sizeof(uint64_t), std::ios::beg);
    
    uint64_t current_key;
    std::vector<float> embedding(dimension_);
    const size_t block_size = sizeof(uint64_t) + dimension_ * sizeof(float);

    while (file_.good() && file_.read(reinterpret_cast<char*>(&current_key), sizeof(current_key))) {
        if (current_key == key) {
            // 找到匹配的key，读取embedding
            if (!file_.read(reinterpret_cast<char*>(embedding.data()), dimension_ * sizeof(float))) {
                throw std::runtime_error("读取embedding vector数据失败");
            }
            return embedding;
        } else {
            // 跳过当前embedding
            file_.seekg(dimension_ * sizeof(float), std::ios::cur);
            if (!file_.good()) {
                break;
            }
        }
    }

    // 如果执行到这里，说明没有找到匹配的key
    throw std::runtime_error("Key " + std::to_string(key) + " 未找到");
}

