#include "kvstore.h"

#include "skiplist.h"
#include "sstable.h"
#include "utils.h"
#include "storage/svtable.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <fstream>
#include <cmath>
#include <unordered_map>

#include <mytimer.h>

#include <pthread.h>

using SimKVTuple = std::tuple<double, uint64_t, std::string>;


static const std::string DEL = "~DELETED~";
const uint32_t MAXSIZE       = 2 * 1024 * 1024;

// 使用自定义比较函数创建小顶堆，使得相似度最小的在堆顶
auto comp = [](const SimKVTuple& a, const SimKVTuple& b) {
    return std::get<0>(a) > std::get<0>(b); // 注意这里是大于号，创建小顶堆
};

struct ThreadArgs
{
    std::map<uint64_t, std::vector<float>>::iterator it_begin;
    std::map<uint64_t, std::vector<float>>::iterator it_end;
    std::priority_queue<SimKVTuple, 
                    std::vector<SimKVTuple>, 
                    decltype(comp)> 
        *top_k;
    pthread_mutex_t *mutex;
    std::vector<float> *query_vector;
    int k;
    KVStore* store;
};

    


void* thread(void* args) {
    ThreadArgs a = *(ThreadArgs *) args;
    auto it_begin = a.it_begin;
    auto it_end = a.it_end;
    for (auto it = it_begin; it != it_end; it++) {
        // 计算余弦相似度
        double similarity = cal(*(a.query_vector), it->second);


        pthread_mutex_lock(a.mutex);

        if (a.top_k->size() < a.k) {
            std::string res = a.store->get(it->first);
            if (res.length() && res != DEL) {
                a.top_k->push(std::make_tuple(similarity, it->first, res));
            }
        } else if (similarity > std::get<0>(a.top_k->top())) {
            std::string res = a.store->get(it->first);
            if (res.length() && res != DEL) {
                a.top_k->pop();
                a.top_k->push(std::make_tuple(similarity, it->first, res));
            }
        }
        
        // if (res.length() && res != DEL) {
        //     // 如果堆中元素少于k个，直接添加
        //     if (a.top_k->size() < a.k) {
        //         a.top_k->push(std::make_tuple(similarity, it->first, res));
        //     } 
        //     // 否则只有当相似度大于当前堆顶的最小相似度时，才插入
        //     else if (similarity > std::get<0>(a.top_k->top())) {
        //         a.top_k->pop();
        //         a.top_k->push(std::make_tuple(similarity, it->first, res));
        //     }
        // }
        pthread_mutex_unlock(a.mutex);
    }

    return nullptr;
}

std::vector<std::pair<uint64_t, std::string>> mergeSort( std::vector<std::pair<uint64_t, std::string>> &left, 
                std::vector<std::pair<uint64_t, std::string>> &right) {

    std::vector<std::pair<uint64_t, std::string>> ret;
    size_t i = 0, j = 0;  
    while (i < left.size() && j < right.size()) {  
        if (left[i].first < right[j].first) {  
            ret.push_back(left[i]);  
            ++i;  
        } else if (left[i].first > right[j].first) {  
            ret.push_back(right[j]);  
            ++j;  
        } else {  
            // 当键相同，选择右边的值（删除先遇到的）  
            ret.push_back(right[j]);  
            ++j;  
            ++i; // 移动左边的键  
        }  
    }  
    
    // 将左边剩余元素加入结果  
    while (i < left.size()) {  
        ret.push_back(left[i]);  
        ++i;  
    }  

    // 将右边剩余元素加入结果  
    while (j < right.size()) {  
        ret.push_back(right[j]);  
        ++j;  
    } 

    return ret; 
}



KVStore::KVStore(const std::string &dir, bool isEnableHNSW) :
    KVStoreAPI(dir), // read from sstables
    isEnableHNSW(isEnableHNSW)
{
    for (totalLevel = 0;; ++totalLevel) {
        std::string path = dir + "/level-" + std::to_string(totalLevel) + "/";
        std::vector<std::string> files;
        if (!utils::dirExists(path)) {
            totalLevel--;
            break; // stop read
        }
        int nums = utils::scanDir(path, files);
        sstablehead cur;
        for (int i = 0; i < nums; ++i) {       // 读每一个文件头
            std::string url = path + files[i]; // url, 每一个文件名
            cur.loadFileHead(url.data());
            sstableIndex[totalLevel].push_back(cur);
            TIME = std::max(TIME, cur.getTime()); // 更新时间戳
        }
    }
}

KVStore::~KVStore()
{
    //持久化vec
    SVTable sv;
    sv.putFile(&vector_buffer);
    //持久化kv
    sstable ss(s);
    if (!ss.getCnt())
        return; // empty sstable
    std::string path = std::string("./data/level-0/");
    if (!utils::dirExists(path)) {
        utils::_mkdir(path.data());
        totalLevel = 0;
    }
    ss.putFile(ss.getFilename().data());
    compaction(); // 从0层开始尝试合并
}

/**
 * Insert/Update the key-value pair.
 * No return values for simplicity.
 */
void KVStore::put(uint64_t key, const std::string &val) {
    //std::cout << "[PUT] key=" << key << ", val_len=" << val.length() << std::endl;
    std::vector<float> vector = std::vector<float>(DIM, std::numeric_limits<float>::max());
    if (val != DEL && isEnableHNSW) {
        vector = embedding_single(val);
    }
    
    
    // 调用重载版本的put函数
    put(key, val, vector);
}

/**
 * Insert/Update the key-value pair with a pre-computed embedding vector.
 * This version bypasses the embedding process.
 */
void KVStore::put(uint64_t key, const std::string &val, const std::vector<float> &vector) {
    // 直接存储预计算的向量
        vectors[key] = vector;
    if (val != DEL && isEnableHNSW) {
        
        
        // 插入小世界索引
        myHNSW.insert(vectors[key], key);

        // 将向量添加到buffer中，稍后批量持久化
        //vector_buffer[key] = vectors[key];
    }
    
    // 以下部分与原始put函数相同，处理字符串存储
    uint32_t nxtsize = s->getBytes();
    std::string res  = s->search(key);
    if (!res.length()) { // new add
        nxtsize += 12 + val.length();
    } else
        nxtsize = nxtsize - res.length() + val.length(); // change string
        
    if (nxtsize + 10240 + 32 <= MAXSIZE)
        s->insert(key, val); // 小于等于（不超过） 2MB
    else {
        // 持久化 vec
        SVTable sv;
        sv.putFile(&vector_buffer);

        // 持久化 kv
        sstable ss(s);
        s->reset();
        std::string url  = ss.getFilename();
        std::string path = "./data/level-0";
        if (!utils::dirExists(path)) {
            utils::mkdir(path.data());
            totalLevel = 0;
        }
        addsstable(ss, 0);      // 加入缓存
        ss.putFile(url.data()); // 加入磁盘
        compaction();
        s->insert(key, val);
    }
}

/**
 * Returns the (string) value of the given key.
 * An empty string indicates not found.
 */
std::string KVStore::get(uint64_t key) //
{
    //std::cout << "[GET] key=" << key << std::endl;
    uint64_t time = 0;
    int goalOffset;
    uint32_t goalLen;
    std::string goalUrl;
    std::string res = s->search(key);
    if (res.length()) { // 在memtable中找到, 或者是deleted，说明最近被删除过，
                        // 不用查sstable
        if (res == DEL)
            return "";
        return res;
    }
    for (int level = 0; level <= totalLevel; ++level) {
        for (sstablehead it : sstableIndex[level]) {
            if (key < it.getMinV() || key > it.getMaxV())
                continue;
            uint32_t len;
            int offset = it.searchOffset(key, len);
            if (offset == -1) {
                if (!level)
                    continue;
                else
                    break;
            }
            // sstable ss;
            // ss.loadFile(it.getFilename().data());
            if (it.getTime() > time) { // find the latest head
                time       = it.getTime();
                goalUrl    = it.getFilename();
                goalOffset = offset + 32 + 10240 + 12 * it.getCnt();
                goalLen    = len;
            }
        }
        if (time)
            break; // only a test for found
    }
    if (!goalUrl.length())
        return ""; // not found a sstable
    res = fetchString(goalUrl, goalOffset, goalLen);
    if (res == DEL)
        return "";
    return res;
}

/**
 * Delete the given key-value pair if it exists.
 * Returns false iff the key is not found.
 */
bool KVStore::del(uint64_t key) {
    //std::cout << "[DEL] key=" << key << std::endl;
    // 从HNSW删除，只保存ID而非向量
    if (isEnableHNSW) {
        for (auto* n: myHNSW.layers[0]) {
            if (n->index == key) {
                myHNSW.deleted_node_ids.insert(n->id);
                //std::cout << "[DEL_add] id=" << n->id << std::endl;
                break;
            }
        }
    }
    
    
    // if (vectors.find(key) != vectors.end()) {
        
    //     // 从全局删除
    //     //vectors.erase(key);
    // }

    // // 同时从vector_buffer中删除
    // if (vector_buffer.erase(key) == 0) {
    //     //标记删除
    //     vector_buffer[key] = std::vector<float>(DIM, std::numeric_limits<float>::max());
    // }
    
    std::string res = get(key);
    if (!res.length())
        return false; // not exist
    put(key, DEL);    // put a del marker
    return true;
}

/**
 * This resets the kvstore. All key-value pairs should be removed,
 * including memtable and all sstables files.
 */
void KVStore::reset() {
    std::cout << "[RESET] 清除所有数据" << std::endl;
    // 清理内存中的数据
    vectors.clear();
    vector_buffer.clear();
    
    // 重置HNSW结构
    myHNSW = HNSW(); // 完全重新初始化HNSW结构
    
    // 清空memtable
    s->reset();
    
    // 清理所有SSTable文件
    std::vector<std::string> files;
    for (int level = 0; level <= totalLevel; ++level) {
        std::string path = std::string("./data/level-") + std::to_string(level);
        int size = utils::scanDir(path, files);
        for (int i = 0; i < size; ++i) {
            std::string file = path + "/" + files[i];
            utils::rmfile(file.data());
        }
        files.clear(); // 清空文件列表以便重用
        utils::rmdir(path.data());
        sstableIndex[level].clear();
    }
    totalLevel = -1;
    
    // 清理向量和索引相关文件
    utils::rmfile("./embedding_data/vectors.bin");
    
    // 使用递归删除函数清理HNSW索引文件夹
    std::string hnsw_dir = "./hnsw_data";
    if (utils::dirExists(hnsw_dir)) {
        utils::rmdir_r(hnsw_dir.c_str());
    }
    
    // 确保embedding_data目录为空后也删除它
    std::string embedding_dir = "./embedding_data";
    if (utils::dirExists(embedding_dir)) {
        files.clear();
        int remaining_files = utils::scanDir(embedding_dir, files);
        if (remaining_files == 0) {
            utils::rmdir(embedding_dir.c_str());
        }
    }
}

/**
 * Return a list including all the key-value pair between key1 and key2.
 * keys in the list should be in an ascending order.
 * An empty string indicates not found.
 */

struct myPair {
    uint64_t key, time;
    int id, index;
    std::string filename;

    myPair(uint64_t key, uint64_t time, int index, int id,
           std::string file) { // construct function
        this->time     = time;
        this->key      = key;
        this->id       = id;
        this->index    = index;
        this->filename = file;
    }
};

struct cmp {
    bool operator()(myPair &a, myPair &b) {
        if (a.key == b.key)
            return a.time < b.time;
        return a.key > b.key;
    }
};


void KVStore::scan(uint64_t key1, uint64_t key2, std::list<std::pair<uint64_t, std::string>> &list) {
    std::vector<std::pair<uint64_t, std::string>> mem;
    // std::set<myPair> heap; // 维护一个指针最小堆
    std::priority_queue<myPair, std::vector<myPair>, cmp> heap;
    // std::vector<sstable> ssts;
    std::vector<sstablehead> sshs;
    s->scan(key1, key2, mem);   // add in mem
    std::vector<int> head, end; // [head, end)
    int cnt = 0;
    if (mem.size())
        heap.push(myPair(mem[0].first, INF, 0, -1, "qwq"));
    for (int level = 0; level <= totalLevel; ++level) {
        for (sstablehead it : sstableIndex[level]) {
            if (key1 > it.getMaxV() || key2 < it.getMinV())
                continue; // 无交集
            int hIndex = it.lowerBound(key1);
            int tIndex = it.lowerBound(key2);
            if (hIndex < it.getCnt()) { // 此sstable可用
                // sstable ss; // 读sstable
                std::string url = it.getFilename();
                // ss.loadFile(url.data());

                heap.push(myPair(it.getKey(hIndex), it.getTime(), hIndex, cnt++, url));
                head.push_back(hIndex);
                if (it.search(key2) == tIndex)
                    tIndex++; // tIndex为第一个不可的
                end.push_back(tIndex);
                // ssts.push_back(ss); // 加入ss
                sshs.push_back(it);
            }
        }
    }
    uint64_t lastKey = INF; // only choose the latest key
    while (!heap.empty()) { // 维护堆
        myPair cur = heap.top();
        heap.pop();
        if (cur.id >= 0) { // from sst
            if (cur.key != lastKey) {
                lastKey         = cur.key;
                uint32_t start  = sshs[cur.id].getOffset(cur.index - 1);
                uint32_t len    = sshs[cur.id].getOffset(cur.index) - start;
                uint32_t scnt   = sshs[cur.id].getCnt();
                std::string res = fetchString(cur.filename, 10240 + 32 + scnt * 12 + start, len);
                if (res.length() && res != DEL)
                    list.emplace_back(cur.key, res);
            }
            if (cur.index + 1 < end[cur.id]) { // add next one to heap
                heap.push(myPair(sshs[cur.id].getKey(cur.index + 1), cur.time, cur.index + 1, cur.id, cur.filename));
            }
        } else { // from mem
            if (cur.key != lastKey) {
                lastKey         = cur.key;
                std::string res = mem[cur.index].second;
                if (res.length() && res != DEL)
                    list.emplace_back(cur.key, mem[cur.index].second);
            }
            if (cur.index < mem.size() - 1) {
                heap.push(myPair(mem[cur.index + 1].first, cur.time, cur.index + 1, -1, cur.filename));
            }
        }
    }
}


void KVStore::compaction() {
    //std::cout << "[COMPACTION] 开始压缩，总层级=" << totalLevel << std::endl;
    int curLevel = 0;
    
    for (curLevel = 0; curLevel <= totalLevel; ++curLevel) {
        std::string path = "./data/level-" + std::to_string(curLevel) + "/";
        std::vector<std::string> files;
        int nums = utils::scanDir(path, files);
        
        // 如果当前层的文件数量超过阈值，则进行合并  
        if (nums > (1 << (curLevel + 1))) {
            // 用于存储合并后的数据
            std::vector<std::pair<uint64_t, std::string>> mergedData;
            std::vector<sstablehead> heads;

            //对得到的文件进行排序
            std::sort(files.begin(), files.end(), 
                [](const std::string& a, const std::string& b) {
                    try {
                        int numA = std::stoi(a);
                        int numB = std::stoi(b);
                        return numA < numB;
                    } catch (const std::invalid_argument& e) {
                        return false;
                    }
                }
            );

            // 按顺序读取所有 SSTable 文件的头信息，同时选取时间戳最小的几个文件
            //同时筛选出需要合并的项目
            uint64_t conflict_min = INF;
            uint64_t conflict_max = 0;
            long fileNum = nums;
            for (const auto& file : files) {
                // if (curLevel == 0) {
                //     if (fileNum > 0) {
                //         fileNum --;
                //     } else {
                //         break;
                //     }
                // } else {
                //     if (fileNum > 1 << (curLevel + 1)) {
                //         fileNum --;
                //     } else {
                //         break;
                //     }
                // }
                sstablehead head;
                head.loadFileHead((path + file).data());
                heads.push_back(head);
                conflict_max = conflict_max > head.getMaxV() ? conflict_max : head.getMaxV();
                conflict_min = conflict_min < head.getMinV() ? conflict_min : head.getMinV();
                // TODO
                //if (nums > (curLevel==0?0:(1 << (curLevel + 1)))) {
                    // sstablehead head;
                    // head.loadFileHead((path + file).data());
                    // heads.push_back(head);
                    // conflict_max = conflict_max > head.getMaxV() ? conflict_max : head.getMaxV();
                    // conflict_min = conflict_min < head.getMinV() ? conflict_min : head.getMinV();
                //     nums--;
                // }
                // if (head.getMinV() > conflict_max || head.getMaxV() < conflict_min) {
                //     continue;
                // } else {
                //     heads.push_back(head);
                //     conflict_max = std::max(conflict_max, head.getMaxV());
                //     conflict_min = std::min(conflict_min, head.getMinV());
                // }
                
            }

            //获取下一level文件，并筛选
            std::vector<std::string> nextFiles;
            std::string nextPath = "./data/level-" + std::to_string(curLevel + 1) + "/";
            if (!utils::dirExists(nextPath)) {
                utils::mkdir(nextPath.data());
                totalLevel++;
            }
            int nextNums = utils::scanDir(nextPath, nextFiles);
            for (const auto& file : nextFiles) {
                sstablehead head;
                head.loadFileHead((nextPath + file).data());
                // if (nums > (curLevel==0?0:(1 << (curLevel + 1)))) {
                //     sstablehead head;
                //     head.loadFileHead((path + file).data());
                //     heads.push_back(head);
                //     conflict_max = conflict_max > head.getMaxV() ? conflict_max : head.getMaxV();
                //     conflict_min = conflict_min < head.getMinV() ? conflict_min : head.getMinV();
                //     nums--;
                // }
                if (head.getMinV() > conflict_max || head.getMaxV() < conflict_min) {
                    continue;
                } else {
                    heads.push_back(head);
                    // conflict_max = std::max(conflict_max, head.getMaxV());
                    // conflict_min = std::min(conflict_min, head.getMinV());
                }
            }

            //再次对heads进行排序，保证加入下一行之后仍能保证顺序
            std::sort(heads.begin(), heads.end(), 
                [](const sstablehead& a, const sstablehead& b) {
                    try {
                        int numA = a.getTime();
                        int numB = b.getTime();
                        return numA < numB;
                    } catch (const std::invalid_argument& e) {
                        return false;
                    }
                }
            );

            // 按顺序读取每个 SSTable 的数据
            for (size_t i = 0; i < heads.size(); ++i) {
                //std::vector<std::pair<uint64_t, std::string>> oldData = mergedData;
                std::vector<std::pair<uint64_t, std::string>> newData;
                sstable ss;
                ss.loadFile(heads[i].getFilename().data());
                for (int j = 0; j < ss.getCnt(); ++j) {
                    newData.push_back({ss.getKey(j), ss.getData(j)});
                }
                mergedData = mergeSort(mergedData, newData);
            }


            // 分割合并后的数据为多个 SSTable
            long i = 0;
            uint64_t len = mergedData.size();
            while (true) {
                sstable ss;
                ss.setTime(++TIME);

                //将ss持久化保存为二进制文件
                while (i < len) {
                    uint64_t key = mergedData[i].first;
                    std::string value = mergedData[i].second;
                    if (ss.checkSize(value, curLevel + 1, 0)) {
                        break;
                    } 
                    ss.insert(key, value);
                    i++;
                }
                if (i >= len) {
                    ss.checkSize("", curLevel + 1, 1);
                    addsstable(ss, curLevel + 1);
                    break;
                }

                addsstable(ss, curLevel + 1);
            }


            // 删除旧的 SSTable 文件
            for (auto& head : heads) {
                delsstable(head.getFilename());
            }

            // 更新索引
            // for (int i = 0; i <= sstableCount; ++i) {
            //     sstable newSSTable;
            //     newSSTable.loadFile((path + "merged_" + std::to_string(curLevel) + "_" + 
            //                        std::to_string(i) + ".sst").data());
            //     addsstable(newSSTable, curLevel + 1);
            // }
        } 
    }
}

void KVStore::delsstable(std::string filename) {
    //std::cout << "[DEL_SSTABLE] 删除文件: " << filename << std::endl;
    for (int level = 0; level <= totalLevel; ++level) {
        int size = sstableIndex[level].size(), flag = 0;
        for (int i = 0; i < size; ++i) {
            if (sstableIndex[level][i].getFilename() == filename) {
                sstableIndex[level].erase(sstableIndex[level].begin() + i);
                flag = 1;
                break;
            }
        }
        if (flag)
            break;
    }
    int flag = utils::rmfile(filename.data());
    if (flag != 0) {
        std::cout << "删除失败: " << strerror(errno) << std::endl;
    }
}

void KVStore::addsstable(sstable ss, int level) {
    //std::cout << "[ADD_SSTABLE] level=" << level << ", 文件=" << ss.getHead().getFilename() << std::endl;
    sstableIndex[level].push_back(ss.getHead());
}

char strBuf[2097152];

/**
 * @brief Fetches a substring from a file starting at a given offset.
 *
 * This function opens a file in binary read mode, seeks to the specified start offset,
 * reads a specified number of bytes into a buffer, and returns the buffer as a string.
 *
 * @param file The path to the file from which to read the substring.
 * @param startOffset The offset in the file from which to start reading.
 * @param len The number of bytes to read from the file.
 * @return A string containing the read bytes.
 */
std::string KVStore::fetchString(std::string file, int startOffset, uint32_t len) {
    std::ifstream infile(file, std::ios::binary); // 以二进制模式打开文件
    if (!infile) {
        std::cerr << "无法打开文件: " << file << std::endl;
        return ""; // 如果文件无法打开，返回空字符串
    }

    infile.seekg(startOffset); // 定位到指定的偏移量
    std::string result(len, '\0'); // 创建一个指定长度的字符串，初始值为'\0'
    
    infile.read(&(result[0]), len); // 从文件中读取数据到字符串中
    if (infile.gcount() < len) {
        std::cerr << "读取文件时发生错误，读取的字节数少于预期。" << std::endl;
    }

    infile.close(); // 关闭文件
    return result; // 返回读取的字符串
}


std::vector<std::pair<std::uint64_t, std::string>> KVStore::search_knn(std::string query, int k, double* t) {
    // 将查询字符串转换为嵌入向量
    std::vector<float> query_vector = embedding_single(query);
    if (query_vector.empty() || k <= 0) {
        return {}; // 如果无法生成查询向量或k无效，返回空结果
    }
    
    time_point t1 = myclock::now();

    // 使用小顶堆来维护top-k结果，空间复杂度为O(k)
    // 元组结构：<相似度, 键, 值>
    // using SimKVTuple = std::tuple<double, uint64_t, std::string>;
    
    // // 使用自定义比较函数创建小顶堆，使得相似度最小的在堆顶
    // auto comp = [](const SimKVTuple& a, const SimKVTuple& b) {
    //     return std::get<0>(a) > std::get<0>(b); // 注意这里是大于号，创建小顶堆
    // };
    std::priority_queue<SimKVTuple, 
                        std::vector<SimKVTuple>, 
                        decltype(comp)> 
        top_k(comp);
    
    // 遍历所有向量计算相似度
    for (const auto& [key, vec] : vectors) {
        // 计算余弦相似度
        double similarity = cal(query_vector, vec);


        if (top_k.size() < k) {
            std::string res = get(key);
            if (res.length() && res != DEL) {
                top_k.push(std::make_tuple(similarity, key, res));
            }
        } 
        // 否则只有当相似度大于当前堆顶的最小相似度时，才插入
        else if (similarity > std::get<0>(top_k.top())) {
            std::string res = get(key);
            if (res.length() && res != DEL) {
                top_k.pop();
                top_k.push(std::make_tuple(similarity, key, res));
            }
        }
    }
    
    // 从堆中提取结果并按相似度从高到低排序
    std::vector<std::pair<std::uint64_t, std::string>> result;
    std::vector<SimKVTuple> temp;
    
    // 从堆中提取所有元素
    while (!top_k.empty()) {
        temp.push_back(top_k.top());
        top_k.pop();
    }
    
    // 按相似度降序排序
    std::sort(temp.begin(), temp.end(), 
        [](const SimKVTuple& a, const SimKVTuple& b) {
            return std::get<0>(a) > std::get<0>(b);
        });
    
    // 构建最终结果
    for (const auto& item : temp) {
        result.emplace_back(std::get<1>(item), std::get<2>(item));
    }

    time_point t2 = myclock::now();
    if (t) {
        (*t) += std::chrono::duration<double>(t2 -t1).count();
    }
    
    return result;
}

std::vector<std::pair<std::uint64_t, std::string>> KVStore::search_knn_parallel(std::string query, int k, double* t) {
    // 将查询字符串转换为嵌入向量
    std::vector<float> query_vector = embedding_single(query);
    if (query_vector.empty() || k <= 0) {
        return {}; // 如果无法生成查询向量或k无效，返回空结果
    }
    
    time_point t1 = myclock::now();

    std::priority_queue<SimKVTuple, 
                        std::vector<SimKVTuple>, 
                        decltype(comp)> 
        top_k(comp);

    // 创建相关资源
    pthread_mutex_t mutex;
    pthread_mutex_init(&mutex, NULL);
    pthread_t threads[THREAD_NUM];
    ThreadArgs threadArgs[THREAD_NUM];

    auto it_begin = vectors.begin();
    auto it_end = it_begin;
    size_t partSize = vectors.size() / THREAD_NUM;

    for (int i = 0; i < THREAD_NUM; i++) {
        if (i != THREAD_NUM - 1) {
            std::advance(it_end, partSize); 
        } else {
            it_end = vectors.end();
        }

        //创建线程
        threadArgs[i].it_begin = it_begin;
        threadArgs[i].it_end = it_end;
        threadArgs[i].mutex = &mutex;
        threadArgs[i].query_vector = &query_vector;
        threadArgs[i].top_k = &top_k;
        threadArgs[i].k = k;
        threadArgs[i].store = this;
        int rc = pthread_create(&threads[i], NULL, thread, (void *)(&threadArgs[i]));

        std::advance(it_begin, partSize);

    }
    //time_point t1 = myclock::now();


    for (int i = 0; i < THREAD_NUM; i++) {
        pthread_join(threads[i], NULL);
    }
    
    
    // 从堆中提取结果并按相似度从高到低排序
    std::vector<std::pair<std::uint64_t, std::string>> result;
    std::vector<SimKVTuple> temp;
    
    // 从堆中提取所有元素
    while (!top_k.empty()) {
        temp.push_back(top_k.top());
        top_k.pop();
    }
    
    // 按相似度降序排序
    std::sort(temp.begin(), temp.end(), 
        [](const SimKVTuple& a, const SimKVTuple& b) {
            return std::get<0>(a) > std::get<0>(b);
        });
    
    // 构建最终结果
    for (const auto& item : temp) {
        result.emplace_back(std::get<1>(item), std::get<2>(item));
    }

    time_point t2 = myclock::now();
    if (t) {
        (*t) += std::chrono::duration<double>(t2 -t1).count();
    }

    pthread_mutex_destroy(&mutex);
    
    return result;
}

 
std::vector<std::pair<std::uint64_t, std::string>> KVStore::search_knn_hnsw(std::string query, int k, double* t) {
    // 将查询转换为向量
    std::vector<float> query_vector = embedding_single(query);

    // 测试时间
    time_point t1 = myclock::now();
    
    // 使用map.search获取相似向量的索引
    std::vector<std::uint64_t> indices = myHNSW.search(query_vector, k);

    time_point t2 = myclock::now();
    
    // 构建结果集
    std::vector<std::pair<std::uint64_t, std::string>> results;
    for (std::uint64_t idx : indices) {
        std::string value = get(idx);
        // 只添加有效值（非空且非删除标记）
        if (!value.empty() && value != DEL) {
            results.emplace_back(idx, value);
        }
    }
    
    
    if (t) {
        (*t) += std::chrono::duration<double>(t2 -t1).count();
    }
    return results;
}

void KVStore::load_embedding_from_disk(const std::string &data_root) {
    std::string filename = data_root + "/vectors.bin";
    
    // 检查文件是否存在
    if (!utils::fileExists(filename)) {
        std::cerr << "嵌入向量文件不存在: " << filename << std::endl;
        return;
    }
    
    std::ifstream file(filename, std::ios::binary | std::ios::in);
    if (!file) {
        std::cerr << "无法打开嵌入向量文件: " << filename << std::endl;
        return;
    }
    
    // 1. 读取维度并校验
    uint64_t dim;
    file.read(reinterpret_cast<char*>(&dim), sizeof(dim));
    if (!file.good()) {
        std::cerr << "读取向量维度失败" << std::endl;
        file.close();
        return;
    }
    
    if (dim != 768) {
        std::cerr << "向量维度不匹配: 期望768, 实际" << dim << std::endl;
        file.close();
        return;
    }
    
    // 获取文件大小，用于计算数据块数量
    file.seekg(0, std::ios::end);
    std::streampos fileSize = file.tellg();
    file.seekg(0, std::ios::beg);
    
    // 计算数据块数和每个数据块的大小
    uint64_t blockSize = 8 + 4 * dim; // key (8字节) + 向量 (dim * 4字节)
    uint64_t headerSize = 8; // 维度信息 (8字节)
    uint64_t numBlocks = ((uint64_t)(fileSize) - headerSize) / blockSize;
    
    if (numBlocks == 0) {
        std::cerr << "文件中没有嵌入向量数据" << std::endl;
        file.close();
        return;
    }
    
    // 创建临时缓存，用于检测重复key
    std::set<uint64_t> processedKeys;
    
    // 分配向量缓冲区
    std::vector<float> vec(dim);
    
    // 3. 从后向前读取每个数据块
    for (uint64_t i = numBlocks; i > 0; --i) {
        // 定位到第i个数据块
        uint64_t blockOffset = headerSize + (i - 1) * blockSize;
        file.seekg(blockOffset, std::ios::beg);
        
        // 读取key
        uint64_t key;
        file.read(reinterpret_cast<char*>(&key), sizeof(key));
        
        // 读取embedding vector
        file.read(reinterpret_cast<char*>(vec.data()), dim * sizeof(float));
        
        if (!file.good()) {
            std::cerr << "读取第" << i << "个数据块失败" << std::endl;
            continue;
        }
        
        // 4. & 6. 如果key已经处理过，则跳过（因为我们从后往前读，先读到的为最新）
        if (processedKeys.find(key) != processedKeys.end()) {
            continue;
        }
        
        // 5. 检查向量是否被标记为删除
        bool isDeleted = true;
        for (uint64_t j = 0; j < dim; ++j) {
            if (vec[j] != std::numeric_limits<float>::max()) {
                isDeleted = false;
                break;
            }
        }
        
        if (!isDeleted) {
            // 将向量添加到内存中
            vectors[key] = vec;
        }
        
        // 标记该key已处理
        processedKeys.insert(key);
    }
    
    file.close();
    std::cout << "成功从磁盘加载了" << vectors.size() << "个嵌入向量" << std::endl;
}

void KVStore::save_hnsw_index_to_disk(const std::string &hnsw_data_root) {
    std::cout << "[SAVE_HNSW] 开始保存HNSW索引" << std::endl;
    // 确保根目录存在
    if (!utils::dirExists(hnsw_data_root)) {
        utils::mkdir(hnsw_data_root.c_str());
    }
    
    // 创建nodes目录
    std::string nodes_dir = hnsw_data_root + "/nodes";
    if (!utils::dirExists(nodes_dir)) {
        utils::mkdir(nodes_dir.c_str());
    }
    
    // 1. 保存全局参数
    std::string global_header_path = hnsw_data_root + "/global_header.bin";
    std::ofstream global_header_file(global_header_path, std::ios::binary);
    if (!global_header_file) {
        std::cerr << "无法创建HNSW全局参数文件: " << global_header_path << std::endl;
        return;
    }
    
    // 定义全局参数结构
    struct HNSWGlobalHeader {
        uint32_t M;
        uint32_t M_max;
        uint32_t efConstruction;
        uint32_t m_L;
        uint32_t max_level;
        uint32_t num_nodes;
        uint32_t dim;
        uint64_t next_id;  // 保存当前的next_id值，用于加载时继续递增
    };
    
    // 填充全局参数
    HNSWGlobalHeader header;
    header.M = max_connection;
    header.M_max = M_max;
    header.efConstruction = efConstruction;
    header.m_L = m_L;
    header.max_level = myHNSW.crtLevel;
    header.next_id = myHNSW.next_id;
    
    // 计算节点总数（底层节点数）
    header.num_nodes = myHNSW.layers[0].size();
    if (header.num_nodes == 0) {
        return;
    }
    
    // 获取向量维度
    header.dim = vectors.empty() ? 768 : vectors.begin()->second.size();
    
    // 写入全局参数
    global_header_file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    global_header_file.close();
    
    // 2. 保存已删除节点ID
    std::string deleted_nodes_path = hnsw_data_root + "/deleted_nodes.bin";
    std::ofstream deleted_nodes_file(deleted_nodes_path, std::ios::binary);
    if (!deleted_nodes_file) {
        std::cerr << "无法创建HNSW已删除节点文件: " << deleted_nodes_path << std::endl;
        return;
    }
    
    // 写入已删除节点的ID
    for (const auto& id : myHNSW.deleted_node_ids) {
        deleted_nodes_file.write(reinterpret_cast<const char*>(&id), sizeof(uint64_t));
    }
    deleted_nodes_file.close();

    // 3. 保存每个节点的数据
    for (auto* node : myHNSW.layers[0]) {
        std::string node_dir = nodes_dir + "/" + std::to_string(node->id);
        if (!utils::dirExists(node_dir)) {
            utils::mkdir(node_dir.c_str());
        }
        
        // 创建edges目录
        std::string edges_dir = node_dir + "/edges";
        if (!utils::dirExists(edges_dir)) {
            utils::mkdir(edges_dir.c_str());
        }
        
        // 填写edges下邻接表
        Node* level_node = node;
        int cur_level = 0;

        while(level_node) {
            std::string edge_file_path = edges_dir + "/" + std::to_string(cur_level) + ".bin";
            std::ofstream edge_file(edge_file_path, std::ios::binary);
            if (!edge_file) {
                std::cerr << "无法创建边文件: " << edge_file_path << std::endl;
                continue;
            }
            // 写入邻居数量
            uint32_t num_edges = level_node->neighbours.size();
            edge_file.write(reinterpret_cast<const char*>(&num_edges), sizeof(num_edges));

            // 写入每个邻居的ID
            for (auto* neighbor : level_node->neighbours) {
                uint64_t neighbor_id = neighbor->id;
                edge_file.write(reinterpret_cast<const char*>(&neighbor_id), sizeof(neighbor_id));
            }
            
            edge_file.close();
            
            //迭代
            level_node = level_node->higherLevel;
            cur_level++;
        }
                
        // 保存节点头信息和向量数据
        std::string header_path = node_dir + "/header.bin";
        std::ofstream header_file(header_path, std::ios::binary);
        if (!header_file) {
            std::cerr << "无法创建节点头文件: " << header_path << std::endl;
            continue;
        }
        
        // 定义节点头信息结构
        struct NodeHeader {
            uint32_t max_level;         // 节点的最大层级
            uint64_t key_of_embedding_vector; // 节点对应的向量key
            uint32_t vector_dim;        // 向量维度
        };
        
        // 填充节点头信息
        NodeHeader node_header;
        node_header.max_level = cur_level - 1;
        node_header.key_of_embedding_vector = node->index;
        node_header.vector_dim = node->vec.size();
        
        // 写入节点头信息
        header_file.write(reinterpret_cast<const char*>(&node_header), sizeof(node_header));
        
        // 写入向量数据 - 直接从节点的vec字段获取
        header_file.write(reinterpret_cast<const char*>(node->vec.data()), 
                          node->vec.size() * sizeof(float));
        
        header_file.close();
    }
    
    std::cout << "[SAVE_HNSW] HNSW索引保存完成，总节点数: " << header.num_nodes 
              << ", 当前ID计数: " << header.next_id << std::endl;
}

void KVStore::load_hnsw_index_from_disk(const std::string &hnsw_data_root) {
    std::cout << "[LOAD_HNSW] 开始加载HNSW索引" << std::endl;
    // 检查根目录是否存在
    if (!utils::dirExists(hnsw_data_root)) {
        std::cerr << "HNSW索引目录不存在: " << hnsw_data_root << std::endl;
        return;
    }
    
    // 1. 读取全局参数
    std::string global_header_path = hnsw_data_root + "/global_header.bin";
    if (!utils::fileExists(global_header_path)) {
        std::cerr << "HNSW全局参数文件不存在: " << global_header_path << std::endl;
        return;
    }
    
    std::ifstream global_header_file(global_header_path, std::ios::binary);
    if (!global_header_file) {
        std::cerr << "无法打开HNSW全局参数文件: " << global_header_path << std::endl;
        return;
    }
    
    // 定义全局参数结构
    struct HNSWGlobalHeader {
        uint32_t M;
        uint32_t M_max;
        uint32_t efConstruction;
        uint32_t m_L;
        uint32_t max_level;
        uint32_t num_nodes;
        uint32_t dim;
        uint64_t next_id;  // 保存的next_id值
    };
    
    // 读取全局参数
    HNSWGlobalHeader header;
    global_header_file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!global_header_file.good()) {
        std::cerr << "读取HNSW全局参数失败" << std::endl;
        global_header_file.close();
        return;
    }
    global_header_file.close();
    
    // 确保HNSW对象是空的或者已重置
    // 如果有必要，可以先重置HNSW对象
    myHNSW = HNSW(); // 重置HNSW对象
    myHNSW.crtLevel = header.max_level;
    myHNSW.layers.resize(header.max_level + 1);
    myHNSW.next_id = header.next_id;
    
    // 2. 读取已删除节点ID
    std::string deleted_nodes_path = hnsw_data_root + "/deleted_nodes.bin";
    if (utils::fileExists(deleted_nodes_path)) {
        std::ifstream deleted_nodes_file(deleted_nodes_path, std::ios::binary);
        if (deleted_nodes_file) {
            // 读取已删除的节点ID
            uint64_t id;
            while (deleted_nodes_file.read(reinterpret_cast<char*>(&id), sizeof(uint64_t))) {
                myHNSW.deleted_node_ids.insert(id);
            }
            deleted_nodes_file.close();
        }
    }
    
    // 3. 读取节点目录
    std::string nodes_dir = hnsw_data_root + "/nodes";
    if (!utils::dirExists(nodes_dir)) {
        std::cerr << "HNSW节点目录不存在: " << nodes_dir << std::endl;
        return;
    }
    
    // 4. 创建临时存储，将ID映射到节点指针
    std::vector<std::string> node_dirs;
    utils::scanDir(nodes_dir, node_dirs);
    std::unordered_map<uint64_t, Node*> id_to_base_node;
    
    // 第一次遍历：创建所有节点
    for (const auto& node_dir_name : node_dirs) {
        uint64_t node_id = std::stoull(node_dir_name);
        std::string node_dir = nodes_dir + "/" + node_dir_name;
        
        // 读取节点头信息
        std::string header_path = node_dir + "/header.bin";
        if (!utils::fileExists(header_path)) {
            std::cerr << "节点头文件不存在: " << header_path << std::endl;
            continue;
        }
        
        std::ifstream header_file(header_path, std::ios::binary);
        if (!header_file) {
            std::cerr << "无法打开节点头文件: " << header_path << std::endl;
            continue;
        }
        
        // 定义节点头信息结构
        struct NodeHeader {
            uint32_t max_level;         // 节点的最大层级
            uint64_t key_of_embedding_vector; // 节点对应的向量key
            uint32_t vector_dim;        // 向量维度
        };
        
        // 读取节点头信息
        NodeHeader node_header;
        header_file.read(reinterpret_cast<char*>(&node_header), sizeof(node_header));
        if (!header_file.good()) {
            std::cerr << "读取节点头信息失败: " << header_path << std::endl;
            header_file.close();
            continue;
        }
        
        // 读取向量数据
        std::vector<float> vec(node_header.vector_dim);
        header_file.read(reinterpret_cast<char*>(vec.data()), 
                         node_header.vector_dim * sizeof(float));
        if (!header_file.good()) {
            std::cerr << "读取节点向量数据失败: " << header_path << std::endl;
            header_file.close();
            continue;
        }
        header_file.close();
        
        // 获取节点对应的key
        uint64_t key = node_header.key_of_embedding_vector;
        
    
        
        // 创建节点结构，从最高层开始，同时传入已知的node_id
        Node* higher_node = nullptr;
        for (int level = node_header.max_level; level >= 0; level--) {
            Node* node = new Node(key, vec, higher_node, node_id);
            if (higher_node != nullptr) {
                higher_node->lowerLevel = node;
            }
            higher_node = node;
            
            // 将节点添加到对应层
            if (level >= myHNSW.layers.size()) {
                myHNSW.layers.resize(level + 1);
            }
            
            myHNSW.layers[level].push_back(node);
            
            // 若是最底层节点，存储id到节点的映射
            if (level == 0) {
                id_to_base_node[node_id] = node;
            }
        }
    }
    
    // 第二次遍历：构建邻接关系
    for (const auto& node_dir_name : node_dirs) {
        uint64_t node_id = std::stoull(node_dir_name);
        
        // 检查节点是否存在
        if (id_to_base_node.find(node_id) == id_to_base_node.end()) {
            continue;
        }
        
        std::string node_dir = nodes_dir + "/" + node_dir_name;
        std::string edges_dir = node_dir + "/edges";
        if (!utils::dirExists(edges_dir)) {
            std::cerr << "节点边目录不存在: " << edges_dir << std::endl;
            continue;
        }
        
        // 读取节点头信息获取最大层级
        std::string header_path = node_dir + "/header.bin";
        std::ifstream header_file(header_path, std::ios::binary);
        if (!header_file) {
            continue;
        }
        
        struct NodeHeader {
            uint32_t max_level;
            uint64_t key_of_embedding_vector;
            uint32_t vector_dim;
        };
        
        NodeHeader node_header;
        header_file.read(reinterpret_cast<char*>(&node_header), sizeof(node_header));
        header_file.close();
        
        // 获取基础节点（最底层）
        Node* base_node = id_to_base_node[node_id];
        
        // 获取该节点在每一层的指针
        std::vector<Node*> nodes_by_level(node_header.max_level + 1);
        nodes_by_level[0] = base_node;
        Node* current = base_node;
        for (int level = 1; level <= node_header.max_level; level++) {
            current = current->higherLevel;
            nodes_by_level[level] = current;
        }
        
        // 读取每层的边文件
        for (int level = 0; level <= node_header.max_level; level++) {
            std::string edge_file_path = edges_dir + "/" + std::to_string(level) + ".bin";
            if (!utils::fileExists(edge_file_path)) {
                std::cerr << "边文件不存在: " << edge_file_path << std::endl;
                continue;
            }
            
            std::ifstream edge_file(edge_file_path, std::ios::binary);
            if (!edge_file) {
                std::cerr << "无法打开边文件: " << edge_file_path << std::endl;
                continue;
            }
            
            // 读取邻居数量
            uint32_t num_edges;
            edge_file.read(reinterpret_cast<char*>(&num_edges), sizeof(num_edges));
            if (!edge_file.good()) {
                std::cerr << "读取边数量失败: " << edge_file_path << std::endl;
                edge_file.close();
                continue;
            }
            
            // 读取邻居ID并添加到邻接表
            for (uint32_t i = 0; i < num_edges; i++) {
                uint64_t neighbor_id;
                edge_file.read(reinterpret_cast<char*>(&neighbor_id), sizeof(neighbor_id));
                if (!edge_file.good()) {
                    std::cerr << "读取邻居ID失败: " << edge_file_path << std::endl;
                    break;
                }
                
                // 查找邻居节点 - 使用基础节点的映射
                if (id_to_base_node.find(neighbor_id) != id_to_base_node.end()) {
                    // 根据层级找到正确的邻居节点
                    Node* base_neighbor = id_to_base_node[neighbor_id];
                    Node* level_neighbor = base_neighbor;
                    
                    // 向上移动到对应层级
                    for (int l = 0; l < level; l++) {
                        level_neighbor = level_neighbor->higherLevel;
                        if (!level_neighbor) {
                            std::cerr << "错误：邻居节点层级不足，无法建立连接" << std::endl;
                            break;
                        }
                    }
                    
                    if (level_neighbor) {
                        // 添加邻居
                        nodes_by_level[level]->neighbours.push_back(level_neighbor);
                    }
                }
            }
            
            edge_file.close();
        }
    }
    
    std::cout << "[LOAD_HNSW] HNSW索引加载完成，节点总数: " << id_to_base_node.size() 
              << ", 已删除节点数: " << myHNSW.deleted_node_ids.size() << std::endl;
}