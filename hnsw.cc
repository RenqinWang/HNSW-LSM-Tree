#include "hnsw.h"
#include <cmath>
#include <cstdint>
#include <queue>
#include <unordered_set>
#include <algorithm>

int cal_times = 0;

struct CompareByDistance {
    bool operator()(const std::pair<Node*, double>& a, const std::pair<Node*, double>& b) {
        return a.second > b.second; // xiaodingdui
    }
};

void HNSW::insert(std::vector<float> &vec, std::uint64_t index) {
    // 确定是否已有相同的index
    if (!layers.empty() && !layers[0].empty()) {
        for (const auto& n : layers[0]) {
            if (n->index == index) {
                if (deleted_node_ids.find(n->id) == deleted_node_ids.end()) {
                    deleted_node_ids.insert(n->id); 
                    // bool is_same = true;
                    // for (int i = 0; i < n->vec.size(); i++) {
                    //     if (vec[i] != n->vec[i]) {
                    //         is_same = false;
                    //         break;
                    //     }
                    // }

                    // if (!is_same) {
                    //     deleted_node_ids.insert(n->id); 
                    //     break;
                    // } else {
                    //      // return;
                    // }
                }
                
            }
        }
    }

    uint64_t id = next_id;
    next_id++;
    
    /* 确定最高层位置 */
    int level =  my_rand();
    level = (level > 20) ? 20 : level;

    /* 处理超出当前已有层的部分 */
    Node* node = nullptr;
    if (level > crtLevel) {
        layers.resize(level + 1);
    }

    while (level > crtLevel) {
        std::vector<Node*> tmp;
        node = new Node(index, vec, node, id); 
        if (node->higherLevel != nullptr) {
            node->higherLevel->lowerLevel = node;
        }
        tmp.push_back(node);
        layers[level] = tmp;
        level--;
    }

    /* 处理已有层情况 */
    if (crtLevel < 0) {
        crtLevel = layers.size() - 1;
        return;
    }
    Node* nearestNode = layers[crtLevel][0];

    /* 在最顶层到插入层之间：寻找最近点*/
    for (int l = crtLevel; l > level; l--) {
        nearestNode = nearestNode->find_nearest_neighbour(vec);
        if (nearestNode->lowerLevel != nullptr) {
            nearestNode = nearestNode->lowerLevel;
        }
    }
    
    /* 第二步：从level层到第0层，使用BFS策略搜索和建立连接 */    
    while (level >= 0) {
        node = new Node(index, vec, node, id);
        if (node->higherLevel != nullptr) {
            node->higherLevel->lowerLevel = node;
        }

        // 确保nearestNode不为NULL
        if (nearestNode == nullptr) {
            // 如果没有最近节点，就使用当前层的第一个节点
            if (!layers[level].empty()) {
                nearestNode = layers[level][0];
            } else {
                // 如果当前层为空，直接添加节点到该层
                //todo 处理不一定正确
                layers[level].push_back(node);
                continue;
            }
        }

        std::vector<Node*> nodes = BFS_search(nearestNode, vec);
    
        if (nodes.empty()) {
            level--;
            continue;
        }
        nearestNode = nodes[0]->lowerLevel;
        
        // 建立双向连接 // 这部分代码很丑陋，有优化空间
        for (auto& n : nodes) {
            node->neighbours.push_back(n);
            
            // 如果插入邻居数大于M_max
            n->neighbours.push_back(node);
            if (n->neighbours.size() > M_max) {
                double distance = 0;
                int farest_neighbour = 0;
                for (int i = 0; i < n->neighbours.size(); i++) {
                    double curr_dist = cal(n->neighbours[i]->vec, n->vec, true);
                    if (curr_dist > distance) {
                        distance = curr_dist;
                        farest_neighbour = i;
                    }
                }
                n->neighbours.erase(n->neighbours.begin() + farest_neighbour);
            }
            
        }

        layers[level].push_back(node);
        level --;
    }
    
    crtLevel = layers.size() - 1; // 更新当前最高层
}

int HNSW::my_rand() {
    static const double inv_ln2 = 1.0 / log(2.0);
    static const int level_cache_size = 1024;
    static int level_cache[level_cache_size];
    static int cache_ptr = 0;
    static bool cache_initialized = false;
    
    // 初始化缓存
    if (!cache_initialized) {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::geometric_distribution<int> dist(1.0 / m_L);
        for (int i = 0; i < level_cache_size; i++) {
            level_cache[i] = dist(gen);
        }
        cache_initialized = true;
    }
    
    // 从缓存获取层级
    int level = level_cache[cache_ptr];
    cache_ptr = (cache_ptr + 1) % level_cache_size;
    
    return level;
}

Node* Node::find_nearest_neighbour(std::vector<float> &vec, int level) {
    // 迭代实现，避免栈溢出
    Node* current = this;
    Node* best = this;
    double best_dist = cal(current->vec, vec, true);
    
    // 维护visited 防止重复计算
    std::unordered_set<std::uint64_t> visited;
    visited.insert(current->index);

    // 循环level层，从而重复利用visited
    for (int i = level; i > 0; i--) {
        bool improved = true;
        // 只要找到更好的节点就继续搜索
        while (improved) {
            improved = false;
            
            // 查找当前节点的所有邻居中距离最近的
            for (Node* neighbor : current->neighbours) {
                if (visited.find(neighbor->index) != visited.end()) {
                    continue;
                }
                // 立即标记为已访问，防止重复处理
                visited.insert(neighbor->index);
                
                double curr_dist = cal(neighbor->vec, vec, true);
                
                // 更新最佳节点
                if (curr_dist < best_dist) {
                    best = neighbor;
                    best_dist = curr_dist;
                    improved = true;
                }
            }
            
            // 如果找到更好的节点，从该节点继续搜索
            if (improved) {
                current = best;
            }
        }

        if (i != 1 && current->lowerLevel != nullptr) {
            current = current->lowerLevel;
        }
    }
    
    return best;
}

std::vector<std::uint64_t> HNSW::search(std::vector<float> query, int k) {
    Node* nearestNode = layers[crtLevel][0];
    // // 1
    // nearestNode = nearestNode->find_nearest_neighbour(query, crtLevel );

    // // 2
    // for (int i = crtLevel; i > 0; i--) {
    //     nearestNode = nearestNode->find_nearest_neighbour(query)->lowerLevel;
    // }
    // //最后一层
    // nearestNode = nearestNode->find_nearest_neighbour(query);

    // 3
    nearestNode = nearestNode->find_whole_level(query);
    std::vector<Node*> top_k = BFS_search(nearestNode, query, k, true);

    std::vector<std::uint64_t> ret;
    for (Node* tmp : top_k) {
        ret.push_back(tmp->index);
    }
    return ret;
}

// 对删除节点采取lazy实现，仅在最后结果筛选中排除 TODO
std::vector<Node*> HNSW::BFS_search(Node* nearestNode, std::vector<float> &vec, int k, bool isDelete) {

     // 使用优先队列维护与q最近的efConstruction个节点
    std::priority_queue<std::pair<Node*, double>, 
                        std::vector<std::pair<Node*, double>>, 
                        CompareByDistance> candidates; // 候选节点集合
    
    std::priority_queue<std::pair<Node*, double>, 
                        std::vector<std::pair<Node*, double>>, 
                        CompareByDistance> results; // 结果节点集合

    int tolerance = 0; //采取不删去results中的值 而是扩容
    
    std::unordered_set<Node*> visited; // 已访问节点集合
    
    // 初始化，将nearestNode加入候选集合
    double dist = cal(nearestNode->vec, vec, true);
    double longestDist = dist;
    candidates.push({nearestNode, dist});
    results.push({nearestNode, dist});
    visited.insert(nearestNode);
    
    // BFS搜索过程 遍历所有候选人；候选人最多为efConstruction个
    while (!candidates.empty()) {
        tolerance = 0;
        auto current = candidates.top();
        candidates.pop();
        
        // 如果results已满且当前节点距离大于results中最远距离，结束搜索
        if (results.size() >= (efConstruction + tolerance) && current.second > longestDist) {
            break;
        }
        
        // 探索当前节点的所有邻居
        for (auto* neighbor : current.first->neighbours) {
            if (visited.find(neighbor) == visited.end()) {
                visited.insert(neighbor);
                
                double neighborDist = cal(neighbor->vec, vec, true);
                
                // 如果results未满或者neighborDist小于results中最远距离
                if (results.size() < efConstruction + tolerance || neighborDist < longestDist) {
                    candidates.push({neighbor, neighborDist});
                    results.push({neighbor, neighborDist});
                    if (neighborDist > longestDist) {
                        longestDist = (dist + neighborDist) / 2;
                    }
                    
                    // 如果results已满，移除最远的节点
                    if ((results.size() > efConstruction + tolerance) ||
                        (deleted_node_ids.find(neighbor->id) != deleted_node_ids.end())) {
                        tolerance++;
                    }
                }
            }
        }
    }

    std::vector<Node*> top_k;
    while (!results.empty() && top_k.size() < k) {
        auto current_node = results.top().first;
        results.pop();
        
        if (isDelete) {
            // 检查节点是否已被删除
            if (deleted_node_ids.find(current_node->id) != deleted_node_ids.end()) {
                continue;
            }
        }
        
        
        top_k.push_back(current_node);
    }
    return top_k;
}


Node* Node::find_whole_level(std::vector<float> &vec) {
    // 迭代实现，避免栈溢出
    Node* current = this;
    Node* best = this;
    double best_dist = cal(current->vec, vec, true);
    
    // 维护visited 防止重复计算
    std::unordered_set<std::uint64_t> visited;
    visited.insert(current->index);

    while (current != nullptr) {
        bool improved = true;
        best = current;
        // 只要找到更好的节点就继续搜索
        while (improved) {
            improved = false;
            
            
            // 查找当前节点的所有邻居中距离最近的
            for (Node* neighbor : current->neighbours) {
                if (visited.find(neighbor->index) != visited.end()) {
                    continue;
                }
                // 立即标记为已访问，防止重复处理
                visited.insert(neighbor->index);
                
                double curr_dist = cal(neighbor->vec, vec, true);
                
                // 更新最佳节点
                if (curr_dist < best_dist) {
                    best = neighbor;
                    best_dist = curr_dist;
                    improved = true;
                }
            }
            
            // 如果找到更好的节点，从该节点继续搜索
            if (improved) {
                current = best;
            }
        }

        current = best->lowerLevel;
    }
    
    return best;
}

