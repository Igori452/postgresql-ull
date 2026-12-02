#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <array>
#include <tuple>
#include <bit>
#include <stdexcept>
#include <span>
#include <memory>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
#define ULL_ALWAYS_INLINE inline __attribute__((always_inline))
#define ULL_PREFETCH_WRITE(addr) __builtin_prefetch((addr), 1, 3)
#else
#define ULL_ALWAYS_INLINE inline
#define ULL_PREFETCH_WRITE(addr) ((void)0)
#endif

class Hashes 
{
public:
    static constexpr size_t hashDegree = 64;

    // 64-битный финальный миксер MurmurHash3 (fmix64)
    static constexpr uint64_t fmix64(uint64_t x) noexcept
    {
        x ^= x >> 33;
        x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33;
        x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33;
        return x;
    }

#if defined(__AVX2__)
    // Векторный расчет 4 хешей fmix64 за один проход на AVX2 (256-бит регистры)
    // В AVX2 нет аппаратного _mm256_mullo_epi64, поэтому эмулируем 64-битное умножение через 32-битные _mm256_mul_epu32
    static ULL_ALWAYS_INLINE __m256i mul64_avx2(__m256i a, __m256i b) noexcept
    {
        __m256i a_hi = _mm256_srli_epi64(a, 32);
        __m256i b_hi = _mm256_srli_epi64(b, 32);

        __m256i lo_lo = _mm256_mul_epu32(a, b);
        __m256i hi_lo = _mm256_slli_epi64(_mm256_mul_epu32(a_hi, b), 32);
        __m256i lo_hi = _mm256_slli_epi64(_mm256_mul_epu32(a, b_hi), 32);

        return _mm256_add_epi64(lo_lo, _mm256_add_epi64(hi_lo, lo_hi));
    }

    static ULL_ALWAYS_INLINE __m256i fmix64_avx2(__m256i x) noexcept
    {
        const __m256i c1 = _mm256_set1_epi64x(0xff51afd7ed558ccdULL);
        const __m256i c2 = _mm256_set1_epi64x(0xc4ceb9fe1a85ec53ULL);

        x = _mm256_xor_si256(x, _mm256_srli_epi64(x, 33));
        x = mul64_avx2(x, c1);
        x = _mm256_xor_si256(x, _mm256_srli_epi64(x, 33));
        x = mul64_avx2(x, c2);
        x = _mm256_xor_si256(x, _mm256_srli_epi64(x, 33));
        return x;
    }
#endif
};

// Выровненный аллокатор по 64 байта (размер кэш-линии x86_64/ARM64)
template <typename T, std::size_t Alignment = 64>
struct AlignedAllocator 
{
    using value_type = T;

    AlignedAllocator() noexcept = default;
    template <typename U>
    AlignedAllocator(const AlignedAllocator<U, Alignment>&) noexcept {}

    [[nodiscard]] T* allocate(std::size_t n) 
    {
        if (n == 0) return nullptr;
        std::size_t bytes = n * sizeof(T);
        // Округляем размер до кратного Alignment для std::aligned_alloc
        std::size_t padded = (bytes + Alignment - 1) & ~(Alignment - 1);
        void* ptr = std::aligned_alloc(Alignment, padded);
        if (!ptr) throw std::bad_alloc();
        return static_cast<T*>(ptr);
    }

    void deallocate(T* p, std::size_t) noexcept 
    {
        std::free(p);
    }

    template <typename U>
    struct rebind { using other = AlignedAllocator<U, Alignment>; };

    bool operator==(const AlignedAllocator&) const noexcept { return true; }
    bool operator!=(const AlignedAllocator&) const noexcept { return false; }
};

class UltraLogLog 
{
public:
    static constexpr uint8_t MIN_P = 4;
    static constexpr uint8_t MAX_P = 26;

    enum class Estimator 
    {
        FGRA,
        MLE
    };

private:
    uint8_t p_;          // Точность (число бит индекса бакета)
    uint8_t shift_;      // Предвычисленный сдвиг: 64 - p_
    size_t m_;           // Количество бакетов: 2^p
    uint8_t* reg_ptr_;   // Прямой указатель на буфер регистров (исключает двойное разыменование)

    std::vector<uint8_t, AlignedAllocator<uint8_t, 64>> owned_registers_;

    // Вспомогательные методы оценщиков в .cpp
    double estimateFGRA(const std::array<uint32_t, 256>& histogram) const noexcept;
    double estimateMLE(const std::array<uint32_t, 256>& histogram) const noexcept;

public:
    UltraLogLog() = delete;

    // Основной конструктор (выделяет выровненный по 64 байта буфер)
    explicit UltraLogLog(uint8_t p);

    // Конструктор десериализации (копирует состояние из сырого буфера)
    UltraLogLog(uint8_t p, std::span<const uint8_t> rawRegisters);

    // Zero-copy конструктор поверх внешнего буфера (например, palloc в PostgreSQL)
    UltraLogLog(uint8_t p, std::span<uint8_t> externalBuffer, bool initializeZero);

    // Полностью безветвящееся обновление регистра (устраняет Branch Misprediction на любых данных)
    static ULL_ALWAYS_INLINE void updateRegister(uint8_t& reg, uint8_t k) noexcept
    {
        const uint32_t old_val = reg;
        const uint32_t old_k   = old_val >> 2;
        const uint32_t new_k   = k;

        // 1. Ветка подъема (когда new_k > old_k):
        // Если old_k > 0 и (new_k - old_k) < 3, сдвигаем старую маску в историю
        const uint32_t diff_up   = new_k - old_k;
        const uint32_t valid_up  = static_cast<uint32_t>((old_k != 0) & (diff_up < 3));
        // Маска & 3u гарантирует, что сдвиг всегда в безопасных пределах [0..3] без UB
        const uint32_t hist_up   = (((old_val & 0x3u) | 0x4u) >> (diff_up & 3u)) * valid_up;
        const uint32_t cand_up   = (new_k << 2) | (hist_up & 0x3u);

        // 2. Ветка истории (когда new_k <= old_k):
        const uint32_t diff_down = old_k - new_k;
        const uint32_t valid_dn  = static_cast<uint32_t>(diff_down < 3);
        const uint32_t bit_down  = ((0x4u >> (diff_down & 3u)) & 0x3u) * valid_dn;
        const uint32_t cand_down = old_val | bit_down;

        // Компилятор превращает тернарный оператор в одну инструкцию CMOV (без переходов!)
        reg = static_cast<uint8_t>((new_k > old_k) ? cand_up : cand_down);
    }


    // Горячий путь вставки 64-битного хеша (полностью inline)
    ULL_ALWAYS_INLINE void addHash(uint64_t hash) noexcept
    {
        const size_t idx = static_cast<size_t>(hash >> shift_);
        const uint64_t rem = hash << p_;
        // Защита от rem == 0 без ветвления: ставим (1ULL << (p_ - 1)) в младший значащий бит
        // Если все (64 - p_) старших бит rem равны 0, countl_zero вернет (64 - p_), и +1 даст w = 64 - p_ + 1
        const uint64_t guarded = rem | (1ULL << (p_ - 1));
        const uint8_t k = static_cast<uint8_t>(std::countl_zero(guarded) + 1);

        updateRegister(reg_ptr_[idx], k);
    }

    // Вставка одиночного значения
    template <typename T>
    requires std::is_integral_v<T> || std::is_enum_v<T>
    ULL_ALWAYS_INLINE void add(T val) noexcept
    {
        addHash(Hashes::fmix64(static_cast<uint64_t>(val)));
    }

    // Пакетная вставка батча значений (AVX2 + Software Prefetching + ILP-развертка по 8 элементов)
    void addBatch(std::span<const uint64_t> values) noexcept
    {
        const size_t n = values.size();
        const uint8_t p = p_;
        const uint8_t shift = shift_;
        const uint64_t guard_bit = 1ULL << (p - 1);
        uint8_t* const regs = reg_ptr_;

        size_t i = 0;

        // Обработка блоками по 8 элементов для максимального параллелизма инструкций и L1/L2 prefetch
        for (; i + 8 <= n; i += 8)
        {
            alignas(64) uint64_t h[8];

#if defined(__AVX2__)
            __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&values[i]));
            __m256i v1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&values[i + 4]));
            v0 = Hashes::fmix64_avx2(v0);
            v1 = Hashes::fmix64_avx2(v1);
            _mm256_store_si256(reinterpret_cast<__m256i*>(&h[0]), v0);
            _mm256_store_si256(reinterpret_cast<__m256i*>(&h[4]), v1);
#else
            h[0] = Hashes::fmix64(values[i + 0]);
            h[1] = Hashes::fmix64(values[i + 1]);
            h[2] = Hashes::fmix64(values[i + 2]);
            h[3] = Hashes::fmix64(values[i + 3]);
            h[4] = Hashes::fmix64(values[i + 4]);
            h[5] = Hashes::fmix64(values[i + 5]);
            h[6] = Hashes::fmix64(values[i + 6]);
            h[7] = Hashes::fmix64(values[i + 7]);
#endif
            // Вычисляем все 8 индексов и предзагружаем кэш-линии параллельно
            const size_t idx0 = h[0] >> shift; ULL_PREFETCH_WRITE(&regs[idx0]);
            const size_t idx1 = h[1] >> shift; ULL_PREFETCH_WRITE(&regs[idx1]);
            const size_t idx2 = h[2] >> shift; ULL_PREFETCH_WRITE(&regs[idx2]);
            const size_t idx3 = h[3] >> shift; ULL_PREFETCH_WRITE(&regs[idx3]);
            const size_t idx4 = h[4] >> shift; ULL_PREFETCH_WRITE(&regs[idx4]);
            const size_t idx5 = h[5] >> shift; ULL_PREFETCH_WRITE(&regs[idx5]);
            const size_t idx6 = h[6] >> shift; ULL_PREFETCH_WRITE(&regs[idx6]);
            const size_t idx7 = h[7] >> shift; ULL_PREFETCH_WRITE(&regs[idx7]);

            // Вычисляем ранги k без ветвлений
            const uint8_t k0 = static_cast<uint8_t>(std::countl_zero((h[0] << p) | guard_bit) + 1);
            const uint8_t k1 = static_cast<uint8_t>(std::countl_zero((h[1] << p) | guard_bit) + 1);
            const uint8_t k2 = static_cast<uint8_t>(std::countl_zero((h[2] << p) | guard_bit) + 1);
            const uint8_t k3 = static_cast<uint8_t>(std::countl_zero((h[3] << p) | guard_bit) + 1);
            const uint8_t k4 = static_cast<uint8_t>(std::countl_zero((h[4] << p) | guard_bit) + 1);
            const uint8_t k5 = static_cast<uint8_t>(std::countl_zero((h[5] << p) | guard_bit) + 1);
            const uint8_t k6 = static_cast<uint8_t>(std::countl_zero((h[6] << p) | guard_bit) + 1);
            const uint8_t k7 = static_cast<uint8_t>(std::countl_zero((h[7] << p) | guard_bit) + 1);

            // Обновляем регистры
            updateRegister(regs[idx0], k0);
            updateRegister(regs[idx1], k1);
            updateRegister(regs[idx2], k2);
            updateRegister(regs[idx3], k3);
            updateRegister(regs[idx4], k4);
            updateRegister(regs[idx5], k5);
            updateRegister(regs[idx6], k6);
            updateRegister(regs[idx7], k7);
        }

        // Хвост батча (< 8 элементов)
        for (; i < n; ++i)
        {
            add(values[i]);
        }
    }

    void merge(const UltraLogLog& other);
    std::tuple<double, double> cardinality(Estimator estimator = Estimator::MLE) const noexcept;

    uint8_t precision() const noexcept { return p_; }
    size_t bucketCount() const noexcept { return m_; }
    std::span<const uint8_t> registers() const noexcept { return {reg_ptr_, m_}; }
    void reset() noexcept;
};