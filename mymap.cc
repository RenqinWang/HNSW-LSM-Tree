#include "mymap.h"
#include <cmath>
#include <cstdint>
#include <queue>
#include <unordered_set>
#include <algorithm>


struct CompareByDistance {
    bool operator()(const std::pair<Node*, double>& a, const std::pair<Node*, double>& b) {
        return a.second > b.second; // xiaodingdui
    }
};

void Map::insert(std::vector<float> &vec, std::uint64_t index) {
    int level = 0;
    /* 确定最高层位置 */
    while (m_L * my_rand() < m_L - 1)
    // my_rand() < (1.0 - 1.0 / static_cast<double>(m_L))
    {
        level++;
    }

    /* 处理超出当前已有层的部分 */
    Node* node = nullptr;
    if (level > crtLevel) {
        layers.resize(level + 1);
    }

    while (level > crtLevel) {
        std::vector<Node*> tmp;
        node = new Node(index, vec, node); 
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
        nearestNode = nearestNode->get_nearest_neighbor(vec);
        if (nearestNode->lowerLevel != nullptr) {
            nearestNode = nearestNode->lowerLevel;
        }
    }
    
    /* 第二步：从level层到第0层，使用BFS策略搜索和建立连接 */    
    while (level >= 0) {
        node = new Node(index, vec, node);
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
            return;
        }
        nearestNode = nodes[0]->lowerLevel;
        
        // 建立双向连接 // 这部分代码很丑陋，有优化空间
        for (auto& n : nodes) {
            node->neighbours.push_back(n);
            
            // 如果插入邻居数大于M_max
            n->neighbours.push_back(node);
            if (n->neighbours.size() > M_max) {
                // 删除最远邻居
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

double Map::my_rand() {
    return static_cast<double>(rand()) / RAND_MAX;
}

Node* Node::get_nearest_neighbor(std::vector<float> &vec) {
    //使用贪心方法实现
    Node* ret = this;
    double val = cal(ret->vec, vec, true);
    for (Node* nbs: neighbours) {
        double curr_val = cal(nbs->vec, vec, true);
        if (val > curr_val) {
            ret = nbs;
            val = curr_val;
        }
    }

    if (ret == this) {
        return this;
    } else {
        return ret->get_nearest_neighbor(vec);
    }
}

std::vector<std::uint64_t> Map::search(std::vector<float> query, int k) {
    Node* nearestNode = layers[crtLevel][0];
    for (int i = crtLevel; i > 0; i--) {
        nearestNode = nearestNode->get_nearest_neighbor(query)->lowerLevel;
    }
    // 最后一层
    std::vector<Node*> top_k = BFS_search(nearestNode, query, k);
    std::vector<std::uint64_t> ret;
    for (Node* tmp : top_k) {
        ret.push_back(tmp->index);
    }
    return ret;
}


std::vector<Node*> Map::BFS_search(Node* nearestNode, std::vector<float> &vec, int k) {
     // 使用优先队列维护与q最近的efConstruction个节点
    std::priority_queue<std::pair<Node*, double>, 
                        std::vector<std::pair<Node*, double>>, 
                        CompareByDistance> candidates; // 候选节点集合
    
    std::priority_queue<std::pair<Node*, double>, 
                        std::vector<std::pair<Node*, double>>, 
                        CompareByDistance> results; // 结果节点集合

    int tolerance = 0; //采取不删去results中的值 而是扩容
    double longestDist = 0;
    
    std::unordered_set<Node*> visited; // 已访问节点集合
    
    // 初始化，将nearestNode加入候选集合
    double dist = cal(nearestNode->vec, vec, true);
    candidates.push({nearestNode, dist});
    results.push({nearestNode, dist});
    visited.insert(nearestNode);
    
    // BFS搜索过程 遍历所有候选人；候选人最多为efConstruction个
    while (!candidates.empty()) {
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
                if (results.size() < efConstruction || neighborDist < longestDist) {
                    candidates.push({neighbor, neighborDist});
                    results.push({neighbor, neighborDist});
                    if (neighborDist > longestDist) {
                        longestDist = neighborDist;
                    }
                    
                    // 如果results已满，移除最远的节点
                    if (results.size() > efConstruction + tolerance) {
                        tolerance++;
                    }
                }
            }
        }
    }

    std::vector<Node*> top_k;
    while (!results.empty() && top_k.size() < k) {
        top_k.push_back(results.top().first);
        results.pop();
    }
    return top_k;
}