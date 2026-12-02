#include "SlidingHyperLogLog.hpp"

#include <cmath>
#include <algorithm>
#include <limits>

namespace {

// Константы FGRA из раздела 3.3 и Алгоритма 6 статьи О. Эртля (b = 2, d = 2)
constexpr double TAU  = 0.8194911375910897;
constexpr double V_FGRA = 0.6118931496978437;
constexpr double ETA0 = 4.663135422063788;
constexpr double ETA1 = 2.1378502137958524;
constexpr double ETA2 = 2.781144650979996;
constexpr double ETA3 = 0.9824082545153715;

// Поправка смещения первого порядка для MLE (формула 11)
constexpr double MLE_BIAS_CORRECTION = 0.4814702446159285;

// Теоретические константы относительной стандартной ошибки: sqrt(MVP / 8)
// Для MLE: sqrt(4.631289 / 8) ≈ 0.76086 (на 28% меньше памяти, чем HLL)
// Для FGRA: sqrt(4.895145 / 8) ≈ 0.78224 (на 24% меньше памяти, чем HLL)
constexpr double RSE_FACTOR_MLE  = 0.7608620932862932;
constexpr double RSE_FACTOR_FGRA = 0.7822359778225494;

// Алгоритм 5: Распаковка 8-битного регистра r в 64-битную битовую маску
constexpr uint64_t unpackRegister(uint8_t r) noexcept 
{
    if (r < 4) 
    {
        return 0ULL;
    }
    uint8_t u = r >> 2;
    uint64_t two_bits = static_cast<uint64_t>(r & 0b11);
    return ((0b100ULL | two_bits) << (u - 1));
}

// Алгоритм 4: Упаковка 64-битной битовой маски x (x >= 4) обратно в 8-битный регистр
constexpr uint8_t packRegister(uint64_t x) noexcept 
{
    uint8_t u = static_cast<uint8_t>(62 - std::countl_zero(x));
    uint8_t two_bits = static_cast<uint8_t>((x >> (u - 1)) & 0b11ULL);
    return static_cast<uint8_t>((u << 2) | two_bits);
}

// Вспомогательная функция psi(z) (формула 19)
inline double evalPsi(double z) noexcept 
{
    return z * (z * (z * (ETA0 - ETA1 - ETA2 + ETA3) + (ETA2 - ETA3)) + (ETA1 - ETA3)) + ETA3;
}

// Вспомогательная функция sigma(z) для коррекции малых мощностей (формула 20)
inline double evalSigma(double z) noexcept 
{
    if (z <= 0.0) return 0.0;
    double sum = 0.0;
    double z_pow = z;       // z^(2^u)
    double two_tau_u = 1.0; // 2^(tau * u)
    const double two_tau = std::exp2(TAU);

    for (int u = 0; u < 40; ++u) 
    {
        double z_next = z_pow * z_pow; // z^(2^(u+1))
        double term = two_tau_u * (z_pow - z_next) * evalPsi(z_next);
        sum += term;
        if (std::abs(term) <= 1e-16 * std::abs(sum)) 
        {
            break;
        }
        z_pow = z_next;
        two_tau_u *= two_tau;
    }
    return sum / z;
}

// Вспомогательная функция phi(z) для коррекции больших мощностей (формула 21)
inline double evalPhi(double z) noexcept 
{
    if (z >= 1.0) return 0.0;
    const double two_tau = std::exp2(TAU);
    const double two_minus_tau = std::exp2(-TAU);
    const double factor = std::exp2(-2.0 * TAU) / (2.0 - two_minus_tau);

    double sqrt_z = std::sqrt(z);
    double sum = (2.0 * evalPsi(z) * sqrt_z) / (1.0 + sqrt_z);

    double z_prev = z;       // z^(2^(-u+1))
    double z_curr = sqrt_z;  // z^(2^(-u))
    double denom_tau = two_tau;
    double prod = 1.0 + sqrt_z;

    for (int u = 1; u <= 25; ++u) 
    {
        double z_next = std::sqrt(z_curr); // z^(2^(-u-1))
        prod *= (1.0 + z_next);
        double num = z_next * (2.0 * evalPsi(z_curr) - (z_next + z_curr) * evalPsi(z_prev));
        double term = num / (denom_tau * prod);
        sum += term;

        if (std::abs(term) <= 1e-16 * std::abs(sum)) 
        {
            break;
        }
        z_prev = z_curr;
        z_curr = z_next;
        denom_tau *= two_tau;
    }
    return factor * sum;
}

// В анонимном namespace в UltraLogLog.cpp:
const auto& getMergeLut() noexcept 
{
    static const auto lut = []() {
        std::array<std::array<uint8_t, 256>, 256> table{};
        for (int r1 = 0; r1 < 256; ++r1) 
        {
            for (int r2 = 0; r2 < 256; ++r2) 
            {
                if (r1 == 0) table[r1][r2] = static_cast<uint8_t>(r2);
                else if (r2 == 0) table[r1][r2] = static_cast<uint8_t>(r1);
                else 
                {
                    uint64_t x = unpackRegister(static_cast<uint8_t>(r1)) 
                               | unpackRegister(static_cast<uint8_t>(r2));
                    table[r1][r2] = packRegister(x);
                }
            }
        }
        return table;
    }();
    return lut;
}

} // namespace


UltraLogLog::UltraLogLog(uint8_t p)
    : p_(p),
      shift_(static_cast<uint8_t>(Hashes::hashDegree - p)),
      m_(1ULL << p),
      owned_registers_(1ULL << p, 0)
{
    if (p < MIN_P || p > MAX_P) 
    {
        throw std::invalid_argument("UltraLogLog precision p must be between 4 and 26");
    }
    reg_ptr_ = owned_registers_.data();
}

UltraLogLog::UltraLogLog(uint8_t p, std::span<const uint8_t> rawRegisters)
    : p_(p),
      shift_(static_cast<uint8_t>(Hashes::hashDegree - p)),
      m_(1ULL << p)
{
    if (p < MIN_P || p > MAX_P) 
    {
        throw std::invalid_argument("UltraLogLog precision p must be between 4 and 26");
    }
    if (rawRegisters.size() != m_) 
    {
        throw std::invalid_argument("Raw registers buffer size does not match 2^p");
    }
    owned_registers_.assign(rawRegisters.begin(), rawRegisters.end());
    reg_ptr_ = owned_registers_.data();
}

UltraLogLog::UltraLogLog(uint8_t p, std::span<uint8_t> externalBuffer, bool initializeZero)
    : p_(p),
      shift_(static_cast<uint8_t>(Hashes::hashDegree - p)),
      m_(1ULL << p),
      reg_ptr_(externalBuffer.data())
{
    if (p < MIN_P || p > MAX_P) 
    {
        throw std::invalid_argument("UltraLogLog precision p must be between 4 and 26");
    }
    if (externalBuffer.size() != m_) 
    {
        throw std::invalid_argument("External buffer size does not match 2^p");
    }
    if (initializeZero) 
    {
        std::fill_n(reg_ptr_, m_, 0);
    }
}

void UltraLogLog::merge(const UltraLogLog& other) 
{
    if (p_ != other.p_) 
    {
        throw std::invalid_argument("Cannot merge UltraLogLog sketches with different precisions");
    }

    const auto& lut = getMergeLut();
    const uint8_t* __restrict other_regs = other.reg_ptr_;
    uint8_t* __restrict dst_regs = reg_ptr_;

    for (size_t i = 0; i < m_; ++i) 
    {
        dst_regs[i] = lut[dst_regs[i]][other_regs[i]];
    }
}

void UltraLogLog::reset() noexcept 
{
    std::fill_n(reg_ptr_, m_, 0);
}

double UltraLogLog::estimateFGRA(const std::array<uint32_t, 256>& hist) const noexcept 
{
    const uint8_t w = static_cast<uint8_t>(Hashes::hashDegree - p_ + 1);
    const double m_double = static_cast<double>(m_);

    constexpr double ETA[4] = {ETA0, ETA1, ETA2, ETA3};
    double s = 0.0;

    // Суммируем вклад промежуточных регистров r in [12, 4*w) по формуле (15)
    const uint8_t max_intermediate = static_cast<uint8_t>(4 * w);
    for (uint8_t r = 12; r < max_intermediate; ++r) 
    {
        if (hist[r] > 0) 
        {
            uint8_t u = r >> 2;
            double g_r = std::exp2(-TAU * static_cast<double>(u)) * ETA[r & 0b11];
            s += static_cast<double>(hist[r]) * g_r;
        }
    }

    // Коррекция для малых мощностей: регистры r in {0, 4, 8, 10} (раздел 3.5 и Алгоритм 6)
    const double c0  = static_cast<double>(hist[0]);
    const double c4  = static_cast<double>(hist[4]);
    const double c8  = static_cast<double>(hist[8]);
    const double c10 = static_cast<double>(hist[10]);

    if (c0 + c4 + c8 + c10 > 0.0) 
    {
        double alpha = m_double + 3.0 * (c0 + c4 + c8 + c10);
        double beta  = m_double - c0 - c4;
        double gamma = 4.0 * c0 + 2.0 * c4 + 3.0 * c8 + c10;

        // Уравнение (23)
        double root = (std::sqrt(beta * beta + 4.0 * alpha * gamma) - beta) / (2.0 * alpha);
        double z0 = root * root;
        z0 = z0 * z0; // root^4

        if (c0 > 0.0)  s += c0  * evalSigma(z0);
        if (c4 > 0.0)  s += c4  * std::exp2(-TAU) * evalPsi(z0);
        if (c8 > 0.0)  s += c8  * (std::exp2(-2.0 * TAU) * (z0 * (ETA0 - ETA1) + ETA1));
        if (c10 > 0.0) s += c10 * (std::exp2(-2.0 * TAU) * (z0 * (ETA2 - ETA3) + ETA3));
    }

    // Коррекция для больших мощностей: регистры r in {4w, 4w+1, 4w+2, 4w+3} (раздел 3.6 и Алгоритм 6)
    const double cw0 = static_cast<double>(hist[4 * w]);
    const double cw1 = static_cast<double>(hist[4 * w + 1]);
    const double cw2 = static_cast<double>(hist[4 * w + 2]);
    const double cw3 = static_cast<double>(hist[4 * w + 3]);

    if (cw0 + cw1 + cw2 + cw3 > 0.0) 
    {
        double alpha = m_double + 3.0 * (cw0 + cw1 + cw2 + cw3);
        double beta  = cw0 + cw1 + 2.0 * cw2 + 2.0 * cw3;
        double gamma = m_double + 2.0 * cw0 + cw2 - cw3;

        // Уравнение (24)
        double zw = std::sqrt((std::sqrt(beta * beta + 4.0 * alpha * gamma) - beta) / (2.0 * alpha));
        double zw_sqrt = std::sqrt(zw);

        double s_prime = zw * (1.0 + zw_sqrt) * (ETA0 * cw0 + ETA1 * cw1 + ETA2 * cw2 + ETA3 * cw3);
        s_prime += std::exp2(-TAU) * zw_sqrt * (zw * (ETA0 - ETA2) + ETA2) * (cw0 + cw1);
        s_prime += std::exp2(-TAU) * zw_sqrt * (zw * (ETA1 - ETA3) + ETA3) * (cw2 + cw3);
        s_prime += evalPhi(zw_sqrt) * (cw0 + cw1 + cw2 + cw3);

        s += s_prime / (std::exp2(TAU * static_cast<double>(w)) * (1.0 + zw_sqrt) * (1.0 + zw));
    }

    if (s <= 0.0) 
    {
        return 0.0;
    }

    // Финальная формула (12) с поправкой дельта-метода второго порядка
    double lambda_p = std::pow(m_double, 1.0 + 1.0 / TAU) / (1.0 + ((1.0 + TAU) / 2.0) * (V_FGRA / m_double));
    return lambda_p * std::pow(s, -1.0 / TAU);
}

double UltraLogLog::estimateMLE(const std::array<uint32_t, 256>& hist) const noexcept 
{
    const uint8_t w = static_cast<uint8_t>(Hashes::hashDegree - p_ + 1);
    const double m_double = static_cast<double>(m_);

    // Если все регистры нулевые — мощность строго 0
    if (hist[0] == m_) 
    {
        return 0.0;
    }

    // Вычисляем коэффициенты alpha и beta_u из раздела 3.1 статьи
    double alpha = static_cast<double>(hist[0])
                 + static_cast<double>(hist[4]) / 2.0
                 + static_cast<double>(3 * hist[8] + hist[10]) / 4.0;

    for (uint8_t u = 3; u < w; ++u) 
    {
        double num = static_cast<double>(7 * hist[4 * u] + 3 * hist[4 * u + 1] 
                                       + 5 * hist[4 * u + 2] + hist[4 * u + 3]);
        alpha += std::ldexp(num, -static_cast<int>(u)); // num / 2^u
    }

    double num_w = static_cast<double>(3 * hist[4 * w] + hist[4 * w + 1] + 2 * hist[4 * w + 2]);
    alpha += std::ldexp(num_w, -static_cast<int>(w - 1));

    // Массив коэффициентов beta_u для u in [1, w - 1]
    std::array<uint32_t, 64> beta{};
    beta[1] = hist[4] + hist[10] + hist[13] + hist[15];
    beta[2] = hist[8] + hist[10] + hist[14] + hist[15] + hist[17] + hist[19];

    for (uint8_t u = 3; u <= w - 2; ++u) 
    {
        beta[u] = hist[4 * u]     + hist[4 * u + 1] + hist[4 * u + 2] + hist[4 * u + 3]
                + hist[4 * u + 6] + hist[4 * u + 7] + hist[4 * u + 9] + hist[4 * u + 11];
    }

    beta[w - 1] = hist[4 * w - 4] + hist[4 * w - 3] + hist[4 * w - 2] + hist[4 * w - 1]
    + hist[4 * w]     + hist[4 * w + 1] + 2 * hist[4 * w + 2] + 2 * hist[4 * w + 3];
    // Находим ненулевой диапазон индексов u для ускорения итераций Ньютона
    uint8_t u_min = 1;
    while (u_min < w && beta[u_min] == 0) ++u_min;

    uint8_t u_max = w - 1;
    while (u_max > u_min && beta[u_max] == 0) --u_max;

    // Начальное приближение берем из быстрого оценщика FGRA
    double n_est = estimateFGRA(hist);
    if (n_est <= 0.0) 
    {
        n_est = 1.0;
    }

    // Решаем уравнение d(ln L)/dn = 0 методом Ньютона-Рафсона:
    // f(n)  = -alpha/m + sum_{u} beta_u * (2^-u / m) / (exp(n / (m * 2^u)) - 1) = 0
    // f'(n) = -sum_{u} beta_u * (2^-u / m)^2 * exp(n / (m * 2^u)) / (exp(n / (m * 2^u)) - 1)^2
    const double target = alpha / m_double;

    for (int iter = 0; iter < 30; ++iter) 
    {
        double f_val = -target;
        double f_der = 0.0;

        for (uint8_t u = u_min; u <= u_max; ++u) 
        {
            if (beta[u] == 0) continue;

            double step = std::ldexp(1.0, -static_cast<int>(u)) / m_double; // 1 / (m * 2^u)
            double x = n_est * step;
            double b_u = static_cast<double>(beta[u]);

            if (x < 1e-7) 
            {
                // Разложение Тейлора для численной устойчивости при малых x:
                // 1 / (e^x - 1) ≈ 1/x - 1/2 + x/12
                // e^x / (e^x - 1)^2 ≈ 1/x^2 - 1/12
                f_val += b_u * step * (1.0 / x - 0.5 + x / 12.0);
                f_der -= b_u * step * step * (1.0 / (x * x) - 1.0 / 12.0);
            } 
            else if (x < 35.0) 
            {
                double exp_x = std::exp(x);
                double exp_m1 = exp_x - 1.0;
                f_val += b_u * step / exp_m1;
                f_der -= b_u * step * step * exp_x / (exp_m1 * exp_m1);
            }
        }

        if (f_der == 0.0) break;

        double delta = f_val / f_der;
        n_est -= delta;

        if (n_est <= 0.0) 
        {
            n_est = 0.5 * (n_est + delta);
        }
        if (std::abs(delta) <= 1e-11 * n_est) 
        {
            break;
        }
    }

    // Применяем поправку первого порядка на смещение из формулы (11)
    return n_est / (1.0 + MLE_BIAS_CORRECTION / m_double);
}

std::tuple<double, double> UltraLogLog::cardinality(Estimator estimator) const noexcept 
{
    std::array<uint32_t, 256> histogram{};
    for (size_t i = 0; i < m_; ++i) 
    {
        ++histogram[reg_ptr_[i]];
    }

    double estimate = 0.0;
    double rse = 0.0;

    if (estimator == Estimator::FGRA) 
    {
        estimate = estimateFGRA(histogram);
        rse = (estimate > 0.0) ? (RSE_FACTOR_FGRA / std::sqrt(static_cast<double>(m_))) : 0.0;
    } 
    else 
    {
        estimate = estimateMLE(histogram);
        rse = (estimate > 0.0) ? (RSE_FACTOR_MLE / std::sqrt(static_cast<double>(m_))) : 0.0;
    }

    return {estimate, rse};
}

