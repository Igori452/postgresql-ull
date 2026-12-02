#include "SlidingHyperLogLog.hpp"
#include "citus_hll_wrapper.h"

#include <iostream>
#include <iomanip>
#include <fstream>
#include <vector>
#include <numeric>
#include <random>
#include <cmath>
#include <cassert>
#include <chrono>
#include <algorithm>

// Защита от выброса вычислений оптимизатором компилятора
template <typename T>
inline void doNotOptimize(T const& value) 
{
    asm volatile("" : : "r,m"(value) : "memory");
}

void runSanityChecks() 
{
    std::cout << "[1/4] Running sanity & algebraic checks... ";
    constexpr uint8_t p = 12;
    UltraLogLog a(p), b(p), total(p);
    for (uint64_t i = 0; i < 40000; ++i) { a.add(i); total.add(i); }
    for (uint64_t i = 20000; i < 70000; ++i) { b.add(i); total.add(i); }
    a.merge(b);
    assert(std::ranges::equal(a.registers(), total.registers()));
    std::cout << "[OK]\n";
}

// 1. Сравнение точности (Bias & RMSE) при сопоставимом бюджете памяти (~4-5 КБ)
void benchmarkAccuracyAndMemory(std::ofstream& csv) 
{
    std::cout << "\n[2/4] Equal-Memory Budget Accuracy Benchmark (100 trials per N)\n";
    constexpr uint8_t p_citus = 13; // 2^13 = 8192 бакета * 5 бит = 5120 байт + 3 байта заголовок = 5123 байта (~5.0 КБ)
    constexpr uint8_t p_ull   = 12; // 2^12 = 4096 бакета * 8 бит = 4096 байт (ровно 4.0 КБ, на 20% меньше памяти!)
    constexpr int TRIALS = 100;

    // Замеряем реальный размер скетча в байтах в режиме FULL
    CitusHllHandle* tmp_citus = citus_hll_create(p_citus, 5, -1, 1);
    for (uint64_t i = 0; i < 100000; ++i) citus_hll_add_hash(tmp_citus, Hashes::fmix64(i));
    size_t citus_bytes = citus_hll_size_bytes(tmp_citus);
    citus_hll_destroy(tmp_citus);

    UltraLogLog tmp_ull(p_ull);
    size_t ull_bytes = tmp_ull.registers().size();

    std::cout << "  * Citus HLL   (p=" << (int)p_citus << ", 8192 regs x 5 bit): " << citus_bytes << " bytes\n"
              << "  * UltraLogLog (p=" << (int)p_ull   << ", 4096 regs x 8 bit): " << ull_bytes   << " bytes (-20% memory)\n\n";

    std::cout << std::setw(10) << "True N" << " |"
              << std::setw(14) << "Citus Bias%"
              << std::setw(14) << "Citus RMSE%" << " |"
              << std::setw(14) << "FGRA Bias%"
              << std::setw(14) << "FGRA RMSE%" << " |"
              << std::setw(14) << "MLE Bias%"
              << std::setw(14) << "MLE RMSE%" << "\n";
    std::cout << std::string(100, '-') << "\n";

    csv << "section,p_citus,p_ull,true_n,citus_bytes,ull_bytes,citus_bias_pct,citus_rmse_pct,ull_fgra_bias_pct,ull_fgra_rmse_pct,ull_mle_bias_pct,ull_mle_rmse_pct\n";

    std::mt19937_64 rng(12345);
    uint64_t cardinalities[] = {100, 1000, 10000, 100000, 500000, 1000000};

    for (uint64_t n : cardinalities) 
    {
        double c_bias = 0.0, c_sq = 0.0;
        double f_bias = 0.0, f_sq = 0.0;
        double m_bias = 0.0, m_sq = 0.0;

        for (int t = 0; t < TRIALS; ++t) 
        {
            uint64_t seed = rng();
            CitusHllHandle* citus = citus_hll_create(p_citus, 5, -1, 1);
            UltraLogLog ull(p_ull);

            for (uint64_t i = 0; i < n; ++i) 
            {
                uint64_t h = Hashes::fmix64(i ^ seed);
                citus_hll_add_hash(citus, h);
                ull.addHash(h);
            }

            double est_c = citus_hll_cardinality(citus);
            double est_f = std::get<0>(ull.cardinality(UltraLogLog::Estimator::FGRA));
            double est_m = std::get<0>(ull.cardinality(UltraLogLog::Estimator::MLE));

            double rc = (est_c - n) / static_cast<double>(n);
            double rf = (est_f - n) / static_cast<double>(n);
            double rm = (est_m - n) / static_cast<double>(n);

            c_bias += rc; c_sq += rc * rc;
            f_bias += rf; f_sq += rf * rf;
            m_bias += rm; m_sq += rm * rm;

            citus_hll_destroy(citus);
        }

        double cb_pct = (c_bias / TRIALS) * 100.0;
        double cr_pct = std::sqrt(c_sq / TRIALS) * 100.0;
        double fb_pct = (f_bias / TRIALS) * 100.0;
        double fr_pct = std::sqrt(f_sq / TRIALS) * 100.0;
        double mb_pct = (m_bias / TRIALS) * 100.0;
        double mr_pct = std::sqrt(m_sq / TRIALS) * 100.0;

        std::cout << std::setw(10) << std::noshowpos << n << " |"
                  << std::setw(13) << std::showpos << std::fixed << std::setprecision(3) << cb_pct << "%"
                  << std::setw(13) << std::noshowpos << cr_pct << "%" << " |"
                  << std::setw(13) << std::showpos << fb_pct << "%"
                  << std::setw(13) << std::noshowpos << fr_pct << "%" << " |"
                  << std::setw(13) << std::showpos << mb_pct << "%"
                  << std::setw(13) << std::noshowpos << mr_pct << "%" << "\n";

        csv << "accuracy," << (int)p_citus << "," << (int)p_ull << "," << n << ","
            << citus_bytes << "," << ull_bytes << ","
            << cb_pct << "," << cr_pct << ","
            << fb_pct << "," << fr_pct << ","
            << mb_pct << "," << mr_pct << "\n";
    }
}

// 2. Сравнение скорости вставки (M ops/sec) на разных размерах p и режимах дубликатов
void benchmarkInsertionThroughput(std::ofstream& csv) 
{
    std::cout << "\n[3/4] Core Insertion Throughput Benchmark (10,000,000 items)\n";
    constexpr uint64_t N = 10'000'000;

    // Готовим два датасета заранее:
    // 1) 100% уникальных значений (высокая кардинальность)
    // 2) 100 тыс. уникальных значений с повторами (как в тесте БД)
    std::vector<uint64_t> unique_stream(N);
    std::vector<uint64_t> dup_stream(N);
    for (uint64_t i = 0; i < N; ++i) 
    {
        unique_stream[i] = i;
        dup_stream[i] = i % 100'000ULL;
    }

    std::cout << std::setw(6) << "p"
              << std::setw(16) << "Dataset"
              << std::setw(18) << "Citus HLL (M/s)"
              << std::setw(18) << "ULL Single (M/s)"
              << std::setw(18) << "ULL Batch (M/s)"
              << std::setw(12) << "Speedup\n";
    std::cout << std::string(88, '-') << "\n";

    csv << "\nsection,p,dataset,citus_mops,ull_single_mops,ull_batch_mops,speedup_single_vs_citus\n";

    uint8_t precisions[] = {10, 12, 14, 16, 17};
    for (uint8_t p : precisions) 
    {
        for (int mode = 0; mode < 2; ++mode) 
        {
            const auto& data = (mode == 0) ? unique_stream : dup_stream;
            const char* label = (mode == 0) ? "100% Unique" : "100k Unique";

            // 1. Citus HLL (включая хеширование fmix64 для честного сравнения полного пути вставки)
            CitusHllHandle* citus = citus_hll_create(p, 5, -1, 1);
            auto t0 = std::chrono::high_resolution_clock::now();
            for (uint64_t x : data) 
            {
                citus_hll_add_hash(citus, Hashes::fmix64(x));
            }
            auto t1 = std::chrono::high_resolution_clock::now();
            doNotOptimize(citus_hll_cardinality(citus));
            double citus_sec = std::chrono::duration<double>(t1 - t0).count();
            double citus_mops = (N / 1e6) / citus_sec;
            citus_hll_destroy(citus);

            // 2. UltraLogLog (поштучный add, как в построчном агрегате PostgreSQL)
            UltraLogLog ull_single(p);
            auto t2 = std::chrono::high_resolution_clock::now();
            for (uint64_t x : data) 
            {
                ull_single.add(x);
            }
            auto t3 = std::chrono::high_resolution_clock::now();
            doNotOptimize(ull_single.cardinality());
            double ull_s_sec = std::chrono::duration<double>(t3 - t2).count();
            double ull_s_mops = (N / 1e6) / ull_s_sec;

            // 3. UltraLogLog (пакетный addBatch: AVX2 + prefetch)
            UltraLogLog ull_batch(p);
            auto t4 = std::chrono::high_resolution_clock::now();
            ull_batch.addBatch(data);
            auto t5 = std::chrono::high_resolution_clock::now();
            doNotOptimize(ull_batch.cardinality());
            double ull_b_sec = std::chrono::duration<double>(t5 - t4).count();
            double ull_b_mops = (N / 1e6) / ull_b_sec;

            double speedup = ull_s_mops / citus_mops;

            std::cout << std::setw(6) << (int)p
                      << std::setw(16) << label
                      << std::setw(18) << std::fixed << std::setprecision(2) << citus_mops
                      << std::setw(18) << ull_s_mops
                      << std::setw(18) << ull_b_mops
                      << std::setw(11) << speedup << "x\n";

            csv << "throughput," << (int)p << "," << label << ","
                << citus_mops << "," << ull_s_mops << "," << ull_b_mops << "," << speedup << "\n";
        }
    }
}

// 3. Сравнение скорости слияния (union/merge) и расчета мощности (cardinality)
void benchmarkUnionAndCardinality(std::ofstream& csv) 
{
    std::cout << "\n[4/4] Union/Merge & Cardinality Latency Benchmark (200 daily sketches, p = 12)\n";
    constexpr uint8_t p = 12;
    constexpr int NUM_SKETCHES = 200; // имитация 200 дней из таблицы daily_uniques
    constexpr int ITERS = 500;

    std::vector<CitusHllHandle*> citus_days(NUM_SKETCHES);
    std::vector<UltraLogLog> ull_days;
    ull_days.reserve(NUM_SKETCHES);

    for (int d = 0; d < NUM_SKETCHES; ++d) 
    {
        citus_days[d] = citus_hll_create(p, 5, -1, 1);
        ull_days.emplace_back(p);
        for (uint64_t u = 0; u < 20000; ++u) 
        {
            uint64_t h = Hashes::fmix64(d * 10000ULL + u);
            citus_hll_add_hash(citus_days[d], h);
            ull_days[d].addHash(h);
        }
    }

    // Замер Citus: union 200 скетчей + cardinality
    double citus_card_res = 0.0;
    auto t0 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < ITERS; ++it) 
    {
        CitusHllHandle* acc = citus_hll_create(p, 5, -1, 1);
        for (int d = 0; d < NUM_SKETCHES; ++d) 
        {
            citus_hll_union(acc, citus_days[d]);
        }
        citus_card_res = citus_hll_cardinality(acc);
        doNotOptimize(citus_card_res);
        citus_hll_destroy(acc);
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double citus_us = std::chrono::duration<double, std::micro>(t1 - t0).count() / ITERS;

    // Замер UltraLogLog: merge 200 скетчей + cardinality (FGRA и MLE)
    double ull_fgra_res = 0.0, ull_mle_res = 0.0;
    auto t2 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < ITERS; ++it) 
    {
        UltraLogLog acc(p);
        for (int d = 0; d < NUM_SKETCHES; ++d) 
        {
            acc.merge(ull_days[d]);
        }
        ull_fgra_res = std::get<0>(acc.cardinality(UltraLogLog::Estimator::FGRA));
        doNotOptimize(ull_fgra_res);
    }
    auto t3 = std::chrono::high_resolution_clock::now();
    double ull_fgra_us = std::chrono::duration<double, std::micro>(t3 - t2).count() / ITERS;

    auto t4 = std::chrono::high_resolution_clock::now();
    for (int it = 0; it < ITERS; ++it) 
    {
        UltraLogLog acc(p);
        for (int d = 0; d < NUM_SKETCHES; ++d) 
        {
            acc.merge(ull_days[d]);
        }
        ull_mle_res = std::get<0>(acc.cardinality(UltraLogLog::Estimator::MLE));
        doNotOptimize(ull_mle_res);
    }
    auto t5 = std::chrono::high_resolution_clock::now();
    double ull_mle_us = std::chrono::duration<double, std::micro>(t5 - t4).count() / ITERS;

    // Истинное число уникальных: 200 дней * 10000 шаг + 10000 перекрытие = 2,000,000
    constexpr double TRUE_UNION_N = 2'000'000.0;

    std::cout << "True Union Cardinality: " << static_cast<uint64_t>(TRUE_UNION_N) << "\n";
    std::cout << "Citus HLL (union 200 + card)   : " << std::fixed << std::setprecision(1) << citus_us
              << " us | Est: " << citus_card_res
              << " (Err: " << std::setprecision(3) << std::abs(citus_card_res - TRUE_UNION_N) / TRUE_UNION_N * 100.0 << "%)\n";
    std::cout << "UltraLogLog FGRA (merge + card): " << std::setprecision(1) << ull_fgra_us
              << " us | Est: " << ull_fgra_res
              << " (Err: " << std::setprecision(3) << std::abs(ull_fgra_res - TRUE_UNION_N) / TRUE_UNION_N * 100.0 << "%)\n";
    std::cout << "UltraLogLog MLE  (merge + card): " << std::setprecision(1) << ull_mle_us
              << " us | Est: " << ull_mle_res
              << " (Err: " << std::setprecision(3) << std::abs(ull_mle_res - TRUE_UNION_N) / TRUE_UNION_N * 100.0 << "%)\n";

    csv << "\nsection,sketches,citus_us,ull_fgra_us,ull_mle_us,citus_est,ull_fgra_est,ull_mle_est\n";
    csv << "union_200," << NUM_SKETCHES << "," << citus_us << "," << ull_fgra_us << "," << ull_mle_us << ","
        << citus_card_res << "," << ull_fgra_res << "," << ull_mle_res << "\n";

    for (auto* h : citus_days) citus_hll_destroy(h);
}

int main() 
{
    std::ofstream csv("benchmark_results.csv");
    runSanityChecks();
    benchmarkAccuracyAndMemory(csv);
    benchmarkInsertionThroughput(csv);
    benchmarkUnionAndCardinality(csv);
    std::cout << "\nResults saved to build/benchmark_results.csv\n";
    return 0;
}
