#include "skiplist.h"

// 随机数生成函数
double skiplist::my_rand() {
    return static_cast<double>(rand()) / RAND_MAX;
}

// 随机生成节点的层数
int skiplist::randLevel() {
    int level = 1;
    while (my_rand() < p && level < MAX_LEVEL) {
        level++;
    }
    return level;
}

// 插入键值对
void skiplist::insert(uint64_t key, const std::string &str) {
    // 跳过查找的节点数组
    std::vector<slnode *> update(MAX_LEVEL, nullptr);
    
    // 当前节点从头节点开始
    slnode *cur = head;
    
    // 从最高层开始寻找插入位置
    for (int i = curMaxL - 1; i >= 0; --i) {
        while (cur->nxt[i] != tail && cur->nxt[i]->key < key) {
            cur = cur->nxt[i];
        }
        update[i] = cur;
    }
    
    // 如果找到相同的key，更新值
    cur = cur->nxt[0];
    if (cur != tail && cur->key == key) {
        // 更新bytes：减去旧值长度，加上新值长度
        bytes = bytes - cur->val.size() + str.size();
        cur->val = str;
        return;
    }
    
    // 随机生成新节点的层数
    int level = randLevel();
    
    // 更新当前最大层数
    if (level > curMaxL) {
        for (int i = curMaxL; i < level; ++i) {
            update[i] = head;
        }
        curMaxL = level;
    }
    
    // 创建新节点
    slnode *newNode = new slnode(key, str, NORMAL);
    
    // 更新节点计数和总字节数
    s++;
    bytes += 8 + str.size(); // 8字节的key + 字符串长度
    
    // 更新指针
    for (int i = 0; i < level; ++i) {
        newNode->nxt[i] = update[i]->nxt[i];
        update[i]->nxt[i] = newNode;
    }

    return;
}

// 查找键对应的值
std::string skiplist::search(uint64_t key) {
    slnode *cur = head;
    
    // 从最高层开始查找
    for (int i = curMaxL - 1; i >= 0; --i) {
        while (cur->nxt[i] != tail && cur->nxt[i]->key < key) {
            cur = cur->nxt[i];
        }
    }
    
    cur = cur->nxt[0];
    
    // 如果找到了相同的key，返回对应的值
    if (cur != tail && cur->key == key) {
        return cur->val;
    } else {
        // 未找到返回空字符串
        return "";
    }
}

// 删除键对应的节点
bool skiplist::del(uint64_t key, uint32_t len) {
    std::vector<slnode *> update(MAX_LEVEL, nullptr);
    slnode *cur = head;
    
    // 从最高层开始查找
    for (int i = curMaxL - 1; i >= 0; --i) {
        while (cur->nxt[i] != tail && cur->nxt[i]->key < key) {
            cur = cur->nxt[i];
        }
        update[i] = cur;
    }
    
    cur = cur->nxt[0];
    
    // 如果找到了相同的key
    if (cur != tail && cur->key == key) {
        // 更新节点计数和总字节数
        s--;
        bytes -= (8 + len); // 8字节的key + 指定的值长度
        
        // 从每一层中删除当前节点
        for (int i = 0; i < curMaxL; ++i) {
            if (update[i]->nxt[i] != cur) {
                break;
            }
            update[i]->nxt[i] = cur->nxt[i];
        }
        
        // 如果某些层变为空，更新当前最大层数
        while (curMaxL > 1 && head->nxt[curMaxL - 1] == tail) {
            curMaxL--;
        }
        
        delete cur;
        return true;
    }
    
    return false;
}

// 范围查询
void skiplist::scan(uint64_t key1, uint64_t key2, std::vector<std::pair<uint64_t, std::string>> &list) {
    // 查找大于等于key1的第一个节点
    slnode *cur = lowerBound(key1);
    
    // 遍历直到key2或到达尾节点
    while (cur != tail && cur->key <= key2) {
        list.push_back({cur->key, cur->val});
        cur = cur->nxt[0];
    }
}

// 查找大于等于指定键的第一个节点
slnode *skiplist::lowerBound(uint64_t key) {
    slnode *cur = head;
    
    // 从最高层开始查找
    for (int i = curMaxL - 1; i >= 0; --i) {
        while (cur->nxt[i] != tail && cur->nxt[i]->key < key) {
            cur = cur->nxt[i];
        }
    }
    
    return cur->nxt[0];
}

// 重置跳表结构
void skiplist::reset() {
    // 从最底层开始删除所有非头尾节点
    slnode *cur = head->nxt[0];
    while (cur != tail) {
        slnode *tmp = cur;
        cur = cur->nxt[0];
        delete tmp;
    }
    
    // 重置所有成员变量
    s = 1;
    bytes = 0x0;
    curMaxL = 1;
    
    // 重置头节点的所有层指向尾节点
    for (int i = 0; i < MAX_LEVEL; ++i) {
        head->nxt[i] = tail;
    }
}

// 获取跳表当前占用的字节数
uint32_t skiplist::getBytes() {
    return bytes;
}




