// Local system metrics used by the negative-one resource widget.
//
// The collectors are Windows-only, but the helper functions are pure and covered by
// unit tests. Nothing here talks to the network, requires elevation or reads content.
#pragma once

#include <QHash>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <memory>
#include <optional>

namespace fennec::negone {

struct CpuTimes {
    quint64 idle = 0;
    quint64 kernel = 0;
    quint64 user = 0;
};

// Busy percentage between two GetSystemTimes snapshots. Returns nullopt when the
// counters did not advance.
std::optional<double> cpu_usage_percent(const CpuTimes& previous, const CpuTimes& current);

struct LuidParts {
    quint32 high = 0;
    quint32 low = 0;
};

// Parses a PDH GPU instance name such as
// "pid_1234_luid_0x00000000_0x0000ABCD_phys_0_eng_0_engtype_3D".
std::optional<LuidParts> parse_gpu_luid_instance(const QString& instance);
// Engine type suffix used by the GPU Engine counters ("3D", "Copy", ...).
std::optional<QString> parse_gpu_engine_type(const QString& instance);
quint64 luid_key(quint32 high, quint32 low);
double clamp_percent(double value);

struct NetworkCounters {
    quint64 in_octets = 0;
    quint64 out_octets = 0;
};

struct NetworkRate {
    bool valid = false;
    double rx_bps = 0.0;
    double tx_bps = 0.0;
};

// Sums per-interface 64-bit octet counters over elapsed_ms. Interfaces that were not
// present in `previous` are ignored for this interval (they have no delta yet).
NetworkRate compute_network_rate(const QHash<quint64, NetworkCounters>& previous,
                                 const QHash<quint64, NetworkCounters>& current,
                                 qint64 elapsed_ms);

double used_percent(quint64 used, quint64 total);
QString format_bytes(quint64 bytes);
QString format_rate(double bytes_per_second);

// Fixed-capacity ring buffer for sparklines (oldest first).
class MetricHistory {
public:
    explicit MetricHistory(int capacity = 60);
    void push(double value);
    void clear();
    [[nodiscard]] const QVector<double>& values() const { return values_; }
    [[nodiscard]] int capacity() const { return capacity_; }

private:
    int capacity_ = 60;
    QVector<double> values_;
};

struct GpuCounterReading {
    quint32 high = 0;
    quint32 low = 0;
    double value = 0.0;
};

QHash<quint64, double> sum_gpu_counter_by_luid(const QVector<GpuCounterReading>& readings);

struct GpuMetrics {
    bool available = false;
    bool utilization_valid = false;
    double utilization_percent = 0.0;
    bool memory_valid = false;
    bool memory_total_known = false;
    quint64 memory_used = 0;
    quint64 memory_total = 0;
    QString name;
    QString vendor;
    QString error;
};

struct ResourceMetrics {
    bool cpu_valid = false;
    double cpu_percent = 0.0;

    bool memory_valid = false;
    quint64 memory_used = 0;
    quint64 memory_total = 0;
    double memory_percent = 0.0;

    GpuMetrics gpu;

    bool disk_valid = false;
    quint64 disk_used = 0;
    quint64 disk_total = 0;
    double disk_percent = 0.0;

    bool network_valid = false;
    double rx_bps = 0.0;
    double tx_bps = 0.0;
};

// Windows collectors with cached PDH/DXGI handles. Call prime() once before the first
// displayed sample so CPU/network deltas have a baseline.
class SystemMetricsProvider {
public:
    explicit SystemMetricsProvider(int gpu_index = 0);
    ~SystemMetricsProvider();

    SystemMetricsProvider(const SystemMetricsProvider&) = delete;
    SystemMetricsProvider& operator=(const SystemMetricsProvider&) = delete;

    void prime();
    [[nodiscard]] ResourceMetrics sample();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace fennec::negone