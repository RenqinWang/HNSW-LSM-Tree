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

        using clock = std::chrono::high_resolution_clock;
        using time_point = std::chrono::time_point<clock>;
        using ms = std::chrono::milliseconds;

        // 定义各阶段计时变量
        double trimmed_read_time = 0;
        double put_time = 0;
        double get_time = 0;
        double test_read_time = 0;
        double knn_time = 0;
        time_point t1;
        time_point t2;

		uint64_t i;

        //第一阶段：插入测试
        
        t1 = clock::now();
        auto trimmed_text = read_file("./data/trimmed_text.txt");
        max				  = std::min(max, (uint64_t)trimmed_text.size());
        t2 = clock::now();
        trimmed_read_time = std::chrono::duration<double>(t2 -t1).count();

        t1 = clock::now();
        for (i = 0; i < max; ++i) {
            store.put(i, trimmed_text[i]);
        }
        t2 = clock::now();
        put_time = std::chrono::duration<double>(t2 -t1).count();

        t1 = clock::now();
        for (i = 0; i < max; ++i)
            EXPECT(trimmed_text[i], store.get(i));
        t2 = clock::now();
        get_time = std::chrono::duration<double>(t2 -t1).count();
        // phase();
        

        //第二阶段 knn测试
        
        // run the search_knn, and compare the result to ./data/test_text_ans.txt
        t1 = clock::now();
        auto test_text = read_file("./data/test_text.txt");
        max			   = std::min(max, (uint64_t)test_text.size());
        t2 = clock::now();
        test_read_time = std::chrono::duration<double>(t2 -t1).count();

        std::vector<std::string> ans;
        ans = read_file("./data/test_text_ans.txt");

        phase();

        t1 = clock::now();
        int idx = 0, k = 3;
        for (i = 0; i < max; ++i) {
            //auto res1 = store.search_knn(test_text[i], k);
            auto res = store.search_knn_hnsw(test_text[i], k);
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
        t2 = clock::now();
        knn_time = std::chrono::duration<double>(t2 -t1).count();

        // 打印计时结果 ----------------------------------------
        std::cout << "\n[Time Analysis]\n";
        std::cout << "1. Read trimmed_text:  " << trimmed_read_time << "s\n";
        std::cout << "2. Put operations:     " << put_time << "s\n";
        std::cout << "3. Get operations:     " << get_time << "s\n";
        std::cout << "4. Read test_text:     " << test_read_time << "s\n";
        std::cout << "5. KNN search:         " << knn_time << "s\n";
        std::cout << "Total measured time:   " 
                << trimmed_read_time + put_time + get_time + test_read_time + knn_time 
                << "s\n\n";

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
		phase_with_tolerance(0.15);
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