#include "kvstore.h"

#include "skiplist.h"
#include "sstable.h"
#include "utils.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <fstream>
#include <cmath>

#include <mytimer.h>

static const std::string DEL = "~DELETED~";
const uint32_t MAXSIZE       = 2 * 1024 * 1024;

// struct poi {
//     int sstableId; // vector中第几个sstable
//     int pos;       // 该sstable的第几个key-offset
//     uint64_t time;
//     Index index;
// };

// struct cmpPoi {
//     bool operator()(const poi &a, const poi &b) {
//         if (a.index.key == b.index.key)
//             return a.time < b.time;
//         return a.index.key > b.index.key;
//     }
// };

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



KVStore::KVStore(const std::string &dir) :
    KVStoreAPI(dir) // read from sstables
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

    // 插入naive数组
    vectors[key] = embedding_single(val);
    //插入小世界
    map.insert(vectors[key], key);

    uint32_t nxtsize = s->getBytes();
    std::string res  = s->search(key);
    if (!res.length()) { // new add
        nxtsize += 12 + val.length();
    } else
        nxtsize = nxtsize - res.length() + val.length(); // change string
        
    if (nxtsize + 10240 + 32 <= MAXSIZE)
        s->insert(key, val); // 小于等于（不超过） 2MB
    else {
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

    vectors.erase(key);
    // 是否暂时不需要在小世界中删除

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

    vectors.clear();

    s->reset(); // 先清空memtable
    std::vector<std::string> files;
    for (int level = 0; level <= totalLevel; ++level) { // 依层清空每一层的sstables
        std::string path = std::string("./data/level-") + std::to_string(level);
        int size         = utils::scanDir(path, files);
        for (int i = 0; i < size; ++i) {
            std::string file = path + "/" + files[i];
            utils::rmfile(file.data());
        }
        utils::rmdir(path.data());
        sstableIndex[level].clear();
    }
    totalLevel = -1;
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
        std::cout << "delete fail!" << std::endl;
        std::cout << strerror(errno) << std::endl;
    }
}

void KVStore::addsstable(sstable ss, int level) {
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
    using SimKVTuple = std::tuple<double, uint64_t, std::string>;
    
    // 使用自定义比较函数创建小顶堆，使得相似度最小的在堆顶
    auto comp = [](const SimKVTuple& a, const SimKVTuple& b) {
        return std::get<0>(a) > std::get<0>(b); // 注意这里是大于号，创建小顶堆
    };
    std::priority_queue<SimKVTuple, 
                        std::vector<SimKVTuple>, 
                        decltype(comp)> 
        top_k(comp);
    
    // 遍历所有向量计算相似度
    for (const auto& [key, vec] : vectors) {
        // 计算余弦相似度
        double similarity = cal(query_vector, vec);

        std::string res = get(key);
        
        if (res.length() && res != DEL) {
            // 如果堆中元素少于k个，直接添加
            if (top_k.size() < k) {
                top_k.push(std::make_tuple(similarity, key, res));
            } 
            // 否则只有当相似度大于当前堆顶的最小相似度时，才插入
            else if (similarity > std::get<0>(top_k.top())) {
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


 
std::vector<std::pair<std::uint64_t, std::string>> KVStore::search_knn_hnsw(std::string query, int k, double* t) {
    // 将查询转换为向量
    std::vector<float> query_vector = embedding_single(query);

    // 测试时间
    time_point t1 = myclock::now();
    
    // 使用map.search获取相似向量的索引
    std::vector<std::uint64_t> indices = map.search(query_vector, k);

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

