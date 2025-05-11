#pragma once

#ifndef LSM_MAP
#define LSM_MAP

#include <set>
#include <vector>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <cstdint>
#include <random>
#include <unordered_set>

const int efConstruction = 50; // 可以根据需要调整
const int max_connection = 12; // 每个节点的最大连接数，可以根据需要调整
const int M_max = 18;
const int m_L = 6;

extern int cal_times;


inline double cal(const std::vector<float>& a, const std::vector<float>& b, bool reverse = false) {
    cal_times++;
    if (a.size() != b.size()) {
        return 0;
    }
    
    int n = a.size();
    double dot_product = 0.0;
    double norm_a = 0.0;
    double norm_b = 0.0;
    for (int i = 0; i < n; i++) {
        dot_product += a[i] * b[i];
        norm_a += a[i] * a[i];
        norm_b += b[i] * b[i];
    }
    
    norm_a = sqrt(norm_a);
    norm_b = sqrt(norm_b);
    if (reverse) {
        return 1 - (dot_product / (norm_a * norm_b));
    } else {
        return dot_product / (norm_a * norm_b);
    }
    
}

struct Node
{
    uint64_t id;
    std::vector<Node*> neighbours;
    Node* lowerLevel;
    Node* higherLevel;
    std::uint64_t index;
    std::vector<float> vec;
    Node(std::uint64_t i, std::vector<float> vec, Node* high, uint64_t id)
        : neighbours({}), lowerLevel(nullptr), higherLevel(high), 
        index(i), vec(vec), id(id) {}
    
    Node* find_nearest_neighbour(std::vector<float> &vec, int level = 1);
    Node* find_whole_level(std::vector<float> &vec);
};

class HNSW
{
public:
    HNSW() {
        next_id = 0;
        srand((unsigned)time(nullptr));
        crtLevel = -1;
    }
    ~HNSW() {
        for (std::vector<Node*> layer: layers) {
            for (Node* n: layer) {
                delete n;
            }
        }
    }
    std::vector<std::vector<Node*>> layers;
    int crtLevel;
    
    // 使用ID集合替代向量数组来标记已删除的节点
    std::unordered_set<uint64_t> deleted_node_ids;
    
    uint64_t next_id; // 下一个节点的ID
    
    void insert(std::vector<float> &vec, std::uint64_t index);
    std::vector<std::uint64_t> search(std::vector<float> query, int k);

private:
    int my_rand();
    std::vector<Node*> BFS_search(Node* nearestNode, std::vector<float> &vec, int k = max_connection, bool isDelete = false);
    
};

#endif 