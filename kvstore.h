#pragma once

#include "kvstore_api.h"
#include "skiplist.h"
#include "sstable.h"
#include "sstablehead.h"

#include "embedding.h"
#include <optional>

#include <map>
#include <set>

#include "hnsw.h"
#include "mytimer.h"

const int DIM = 768;
const int THREAD_NUM = 16;



class KVStore : public KVStoreAPI {
    // You can add your implementation here
private:
    skiplist *s = new skiplist(0.5); // memtable
    // std::vector<sstablehead> sstableIndex;  // sstable的表头缓存

    std::vector<sstablehead> sstableIndex[15]; // the sshead for each level

    int totalLevel = -1; // 层数

    std::map<uint64_t, std::vector<float>> vectors;
    
    // 用于缓存需要持久化的key-vector对
    std::map<uint64_t, std::vector<float>> vector_buffer;

    bool isEnableHNSW;
    
    


public:
    KVStore(const std::string &dir, bool isEnableHNSW = true);

    ~KVStore();
    HNSW myHNSW;

    void put(uint64_t key, const std::string &s) override;
    
    // 重载put函数，直接接受向量，绕过embedding过程
    void put(uint64_t key, const std::string &s, const std::vector<float> &vector);

    std::string get(uint64_t key) override;

    bool del(uint64_t key) override;

    void reset() override;

    void scan(uint64_t key1, uint64_t key2, std::list<std::pair<uint64_t, std::string>> &list) override;

    void compaction();

    void delsstable(std::string filename);  // 从缓存中删除filename.sst， 并物理删除
    void addsstable(sstable ss, int level); // 将ss加入缓存

    std::string fetchString(std::string file, int startOffset, uint32_t len);

    std::vector<std::pair<std::uint64_t, std::string>> search_knn(std::string query, int k, double* t = nullptr);

    std::vector<std::pair<std::uint64_t, std::string>> search_knn_parallel(std::string query, int k, double* t = nullptr);

    std::vector<std::pair<std::uint64_t, std::string>> search_knn_hnsw(std::string query, int k, double* t = nullptr);

    void load_embedding_from_disk(const std::string &data_root);

    void save_hnsw_index_to_disk(const std::string &hnsw_data_root);

    void load_hnsw_index_from_disk(const std::string &hnsw_data_root);


};
