#include "../test.h"
#include <fstream>
#include <iostream>
#include <string>

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <fstream>

#include <chrono>
#include <mytimer.h>

extern int timesssss;

std::vector<std::string> read_file(std::string filename) {
	std::ifstream file(filename);
    if (!file.is_open()) {
        std::cerr<<"Failed to open file: "<<filename<<std::endl;
        return {};
    }
    std::string line;
    std::vector<std::string> temp;
    while (std::getline(file, line)) {
        bool exist_alpha = false;
        for (auto c : line) {
            if (isalpha(c)) {
                exist_alpha = true;
                break;
            }
        }
        if (!exist_alpha) {
            continue;
        }
        if (line.empty())
            continue;
        if(line.size() < 70) {
            continue;
        }
        temp.push_back(line);
    }
    file.close();
    return temp;
}

class CorrectnessTest : public Test {
private:
    const uint64_t SIMPLE_TEST_MAX = 512;
    const uint64_t MIDDLE_TEST_MAX  = 1024 * 64;
    const uint64_t LARGE_TEST_MAX  = 1024 * 64;

	void text_test(uint64_t max) {

        // 定义各阶段计时变量
        double put_time = 0;
        double get_time = 0;
        double knn_time = 0;
        double knn_hnsw_time = 0;
        double knn_time_without_ebd = 0;
        double knn_hnsw_time_without_ebd = 0;
        time_point t1;
        time_point t2;

		uint64_t i;

        //第一阶段：插入测试
        
        auto trimmed_text = read_file("./data/trimmed_text.txt");
        max				  = std::min(max, (uint64_t)trimmed_text.size());

        t1 = myclock::now();
        for (i = 0; i < max; ++i) {
            store.put(i, trimmed_text[i]);
        }
        t2 = myclock::now();
        put_time = std::chrono::duration<double>(t2 -t1).count();

        t1 = myclock::now();
        for (i = 0; i < max; ++i)
            EXPECT(trimmed_text[i], store.get(i));
        t2 = myclock::now();
        get_time = std::chrono::duration<double>(t2 -t1).count();
        
        // run the search_knn, and compare the result to ./data/test_text_ans.txt
        auto test_text = read_file("./data/test_text.txt");
        max			   = std::min(max, (uint64_t)test_text.size());

        std::vector<std::string> ans;
        //ans = read_file("./data/test_text_ans.txt");

        phase();

        t1 = myclock::now();
        int idx = 0, k = 3;
        for (i = 0; i < max; ++i) {
            auto res = store.search_knn(test_text[i], k, &knn_time_without_ebd);
            
            for (auto j : res) {
                if(store.get(j.first) != j.second) {
                    std::cerr << "TEST Error @" << __FILE__ << ":" << __LINE__;
                    std::cerr << ", expected " << ans[idx];
                    std::cerr << ", got " << j.second << std::endl;
                }
                //EXPECT(ans[idx], j.second);
                ans.push_back(j.second);
                idx++;
            }
        }
        t2 = myclock::now();
        knn_time = std::chrono::duration<double>(t2 -t1).count();

        

		auto phase_with_tolerance = [this](double tolerance = 0.03) {
			// Report
			std::cout << "  Phase " << (nr_phases + 1) << ": ";
			std::cout << nr_passed_tests << "/" << nr_tests << " ";

			// Calculate tolerance
			double pass_rate		   = static_cast<double>(nr_passed_tests) / nr_tests;
			bool passed_with_tolerance = pass_rate >= (1.0 - tolerance);

			// Count
			++nr_phases;
			if (passed_with_tolerance) {
				++nr_passed_phases;
				std::cout << "[PASS]" << std::endl;
			} else {
                std::cout << "Accept Rate: " << pass_rate * 100 << "%\n";
                std::cout << "The Accept Rate we recommend is more than 85%.\nBecause the embedding model may not act strictly samely between each machine.\n";
			}

			std::cout.flush();

			// Reset
			nr_tests		= 0;
			nr_passed_tests = 0;
		};
		

        // phase2

        t1 = myclock::now();
        idx = 0, k = 3;
        for (i = 0; i < max; ++i) {
            auto res = store.search_knn_hnsw(test_text[i], k, &knn_hnsw_time_without_ebd);
            for (auto j : res) {
                if(store.get(j.first) != j.second) {
                    std::cerr << "TEST Error @" << __FILE__ << ":" << __LINE__;
                    std::cerr << ", expected " << ans[idx];
                    std::cerr << ", got " << j.second << std::endl;
                }
                EXPECT(ans[idx], j.second);
                idx++;
            }
        }
        t2 = myclock::now();
        knn_hnsw_time = std::chrono::duration<double>(t2 -t1).count();
        phase_with_tolerance(0.15);


        // 完善的时间分析输出
        std::cout << "\n[参数设置]\n";
        std::cout << "M_max = " << M_max << "\nefConstruction = " << efConstruction
                  << "\nm_L = " << m_L << "\nM = " << max_connection << std::endl;
        
        std::cout << "[性能与准确率分析]\n";
        std::cout << "KNN search (不含embedding): " << knn_time_without_ebd << "s\n";
        std::cout << "KNN HNSW search (不含embedding): " << knn_hnsw_time_without_ebd << "s\n";
        if (knn_time_without_ebd > 1e-8) {
            std::cout << "HNSW加速后时间变为原来的: " << (knn_hnsw_time_without_ebd / knn_time_without_ebd) << std::endl;
        }
        
	}

public:
    CorrectnessTest(const std::string &dir, bool v = true) : Test(dir, v) {}

    void start_test(void *args = NULL) override {
        std::cout << "===========================" << std::endl;
        std::cout << "KVStore Correctness Test" << std::endl;
        
        store.reset();
        std::cout << "[Text Test]" << std::endl;
        text_test(120);
    }
};

int main(int argc, char *argv[]) {
    bool verbose = (argc == 2 && std::string(argv[1]) == "-v");

    std::cout << "Usage: " << argv[0] << " [-v]" << std::endl;
    std::cout << "  -v: print extra info for failed tests [currently ";
    std::cout << (verbose ? "ON" : "OFF") << "]" << std::endl;
    std::cout << std::endl;
    std::cout.flush();

    CorrectnessTest test("./data", verbose);

    test.start_test();

    return 0;
}