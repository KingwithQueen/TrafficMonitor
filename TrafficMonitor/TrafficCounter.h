#pragma once

#include <cstdint>
#include <limits>
#include <map>
#include <vector>

// No Windows/MFC dependency: the same accounting code is exercised by the tests.
namespace traffic_monitor
{
struct InterfaceCounters
{
    std::uint64_t id;       // NET_LUID, never a table offset or a description
    std::uint64_t received;
    std::uint64_t sent;
};

struct TrafficDelta
{
    std::uint64_t received{};
    std::uint64_t sent{};
    std::uint64_t receive_rate{};
    std::uint64_t send_rate{};
};

inline std::uint64_t SaturatingAdd(std::uint64_t a, std::uint64_t b)
{
    const auto maximum = (std::numeric_limits<std::uint64_t>::max)();
    return b > maximum - a ? maximum : a + b;
}

inline std::uint64_t BytesPerSecond(std::uint64_t bytes, std::uint64_t milliseconds)
{
    if (milliseconds == 0)
        return 0;
    const auto maximum = (std::numeric_limits<std::uint64_t>::max)();
    const auto whole = bytes / milliseconds;
    if (whole > maximum / 1000)
        return maximum;
    const auto remainder = bytes % milliseconds;
    std::uint64_t fraction = 0;
    if (remainder <= maximum / 1000)
        fraction = remainder * 1000 / milliseconds;
    else
    {
        // Extremely large intervals: exact modular addition avoids both integer
        // overflow and floating-point rounding at the uint64 boundary.
        std::uint64_t accumulated = 0;
        for (unsigned i = 0; i < 1000; ++i)
        {
            if (accumulated >= milliseconds - remainder)
            {
                accumulated -= milliseconds - remainder;
                ++fraction;
            }
            else
                accumulated += remainder;
        }
    }
    return SaturatingAdd(whole * 1000, fraction);
}

inline int TrafficPercent(std::uint64_t value, std::uint64_t maximum)
{
    if (maximum == 0)
        return 0;
    if (value >= maximum)
        return 100;
    // floor(floor(value * 1000 / maximum) / 10) == floor(value * 100 / maximum).
    return static_cast<int>(BytesPerSecond(value, maximum) / 10);
}

class TrafficCounter
{
public:
    void Reset()
    {
        m_previous.clear();
        m_has_time = false;
    }

    TrafficDelta Update(const std::vector<InterfaceCounters>& interfaces, std::uint64_t now_ms)
    {
        TrafficDelta result;
        // Preserve the baseline if two reads have the same timestamp. No division
        // by zero, and their bytes are included in the next usable interval.
        if (m_has_time && now_ms <= m_time)
            return result;

        std::map<std::uint64_t, InterfaceCounters> current;
        for (const auto& row : interfaces)
        {
            if (row.id == 0 || !current.emplace(row.id, row).second)
                continue;
            const auto old = m_previous.find(row.id);
            if (!m_has_time || old == m_previous.end())
                continue; // A new interface contributes no lifetime traffic.
            // A driver reset affects only that interface and that direction.
            if (row.received >= old->second.received)
                result.received = SaturatingAdd(result.received, row.received - old->second.received);
            if (row.sent >= old->second.sent)
                result.sent = SaturatingAdd(result.sent, row.sent - old->second.sent);
        }
        if (m_has_time)
        {
            result.receive_rate = BytesPerSecond(result.received, now_ms - m_time);
            result.send_rate = BytesPerSecond(result.sent, now_ms - m_time);
        }
        m_previous.swap(current); // Retire missing interfaces, including their baselines.
        m_time = now_ms;
        m_has_time = true;
        return result;
    }

private:
    std::map<std::uint64_t, InterfaceCounters> m_previous;
    std::uint64_t m_time{};
    bool m_has_time{};
};
}
