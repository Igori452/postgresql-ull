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
#include <cstdlib>

#if defined(__GNUC__) || defined(__clang__)
#define ULL_ALWAYS_INLINE inline __attribute__((always_inline))
#else
#define ULL_ALWAYS_INLINE inline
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
    uint8_t* reg_ptr_;   // Прямой указатель на буфер регистров

    std::vector<uint8_t, AlignedAllocator<uint8_t, 64>> owned_registers_;

    double estimateFGRA(const std::array<uint32_t, 256>& histogram) const noexcept;
    double estimateMLE(const std::array<uint32_t, 256>& histogram) const noexcept;

public:
    UltraLogLog() = delete;

    // Основной конструктор (выделяет выровненный по 64 байта буфер)
    explicit UltraLogLog(uint8_t p);

    // Конструктор десериализации (копирует состояние из сырого буфера)
    UltraLogLog(uint8_t p, std::span<const uint8_t> rawRegisters);

    // Zero-copy конструктор поверх внешнего буфера (palloc в PostgreSQL)
    UltraLogLog(uint8_t p, std::span<uint8_t> externalBuffer, bool initializeZero);

    // Полностью безветвящееся обновление регистра (устраняет Branch Misprediction)
    static ULL_ALWAYS_INLINE void updateRegister(uint8_t& reg, uint8_t k) noexcept
    {
        const uint32_t old_val = reg;
        const uint32_t old_k   = old_val >> 2;
        const uint32_t new_k   = k;

        // 1. Ветка подъема (new_k > old_k): сдвиг предыдущего максимума в 2-битную историю
        const uint32_t diff_up   = new_k - old_k;
        const uint32_t valid_up  = static_cast<uint32_t>((old_k != 0) & (diff_up < 3));
        const uint32_t hist_up   = (((old_val & 0x3u) | 0x4u) >> (diff_up & 3u)) * valid_up;
        const uint32_t cand_up   = (new_k << 2) | (hist_up & 0x3u);

        // 2. Ветка истории (new_k <= old_k): установка бита в истории при разнице < 3
        const uint32_t diff_down = old_k - new_k;
        const uint32_t valid_dn  = static_cast<uint32_t>(diff_down < 3);
        const uint32_t bit_down  = ((0x4u >> (diff_down & 3u)) & 0x3u) * valid_dn;
        const uint32_t cand_down = old_val | bit_down;

        // Компилируется в инструкцию условного перемещения (CMOV) без ветвлений
        reg = static_cast<uint8_t>((new_k > old_k) ? cand_up : cand_down);
    }

    // Горячий путь вставки 64-битного хеша (полностью inline, без ветвлений)
    ULL_ALWAYS_INLINE void addHash(uint64_t hash) noexcept
    {
        const size_t idx = static_cast<size_t>(hash >> shift_);
        const uint64_t rem = hash << p_;
        const uint64_t guarded = rem | (1ULL << (p_ - 1));
        const uint8_t k = static_cast<uint8_t>(std::countl_zero(guarded) + 1);

        updateRegister(reg_ptr_[idx], k);
    }

    // Вставка одиночного целочисленного значения
    template <typename T>
    requires std::is_integral_v<T> || std::is_enum_v<T>
    ULL_ALWAYS_INLINE void add(T val) noexcept
    {
        addHash(Hashes::fmix64(static_cast<uint64_t>(val)));
    }

    void merge(const UltraLogLog& other);
    std::tuple<double, double> cardinality(Estimator estimator = Estimator::MLE) const noexcept;

    uint8_t precision() const noexcept { return p_; }
    size_t bucketCount() const noexcept { return m_; }
    std::span<const uint8_t> registers() const noexcept { return {reg_ptr_, m_}; }
    std::span<uint8_t> registers() noexcept { return {reg_ptr_, m_}; }
    void reset() noexcept;
};