#include "system_metrics.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2ipdef.h>
#include <windows.h>

#include <dxgi.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <QByteArray>
#include <QElapsedTimer>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <limits>

namespace fennec::negone {
namespace {

constexpr double kKb = 1024.0;
constexpr double kMb = kKb * 1024.0;
constexpr double kGb = kMb * 1024.0;
constexpr double kTb = kGb * 1024.0;

std::optional<quint32> parse_hex32(QString text) {
    text = text.trimmed();
    if (text.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) text.remove(0, 2);
    bool ok = false;
    const quint32 value = text.toUInt(&ok, 16);
    if (!ok) return std::nullopt;
    return value;
}

quint64 filetime_to_u64(const FILETIME& time) {
    return (static_cast<quint64>(time.dwHighDateTime) << 32) |
           static_cast<quint64>(time.dwLowDateTime);
}

bool read_cpu_times(CpuTimes* out) {
    if (out == nullptr) return false;
    FILETIME idle{}, kernel{}, user{};
    if (!GetSystemTimes(&idle, &kernel, &user)) return false;
    out->idle = filetime_to_u64(idle);
    out->kernel = filetime_to_u64(kernel);
    out->user = filetime_to_u64(user);
    return true;
}

bool read_memory(quint64* used, quint64* total) {
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status)) return false;
    if (total != nullptr) *total = static_cast<quint64>(status.ullTotalPhys);
    if (used != nullptr) {
        *used = static_cast<quint64>(status.ullTotalPhys - status.ullAvailPhys);
    }
    return true;
}

bool read_disk(quint64* used, quint64* total) {
    QString drive = qEnvironmentVariable("SystemDrive");
    if (drive.isEmpty()) drive = QStringLiteral("C:");
    const QString root = drive + QStringLiteral("\\");
    ULARGE_INTEGER free_available{};
    ULARGE_INTEGER total_bytes{};
    ULARGE_INTEGER total_free{};
    if (!GetDiskFreeSpaceExW(reinterpret_cast<LPCWSTR>(root.utf16()),
                             &free_available, &total_bytes, &total_free)) {
        return false;
    }
    if (total != nullptr) *total = static_cast<quint64>(total_bytes.QuadPart);
    if (used != nullptr) {
        *used = static_cast<quint64>(total_bytes.QuadPart - total_free.QuadPart);
    }
    return true;
}

bool read_network(QHash<quint64, NetworkCounters>* out) {
    if (out == nullptr) return false;
    out->clear();
    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || table == nullptr) return false;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IF_ROW2& row = table->Table[i];
        if (row.OperStatus != IfOperStatusUp) continue;
        if (!row.InterfaceAndOperStatusFlags.HardwareInterface) continue;
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.Type == IF_TYPE_TUNNEL) continue;
        NetworkCounters counters;
        counters.in_octets = static_cast<quint64>(row.InOctets);
        counters.out_octets = static_cast<quint64>(row.OutOctets);
        out->insert(static_cast<quint64>(row.InterfaceLuid.Value), counters);
    }
    FreeMibTable(table);
    return true;
}

QString vendor_name(quint32 vendor_id) {
    switch (vendor_id) {
        case 0x10DE:
            return QStringLiteral("NVIDIA");
        case 0x1002:
            return QStringLiteral("AMD");
        case 0x8086:
            return QStringLiteral("Intel");
        default:
            return QStringLiteral("0x%1").arg(vendor_id, 4, 16, QLatin1Char('0'));
    }
}

struct PdhItem {
    QString name;
    double value = 0.0;
    DWORD status = 0;
};

bool read_pdh_array(PDH_HCOUNTER counter, DWORD format, QVector<PdhItem>* out) {
    if (counter == nullptr || out == nullptr) return false;
    out->clear();
    DWORD buffer_size = 0;
    DWORD item_count = 0;
    PDH_STATUS status = PdhGetFormattedCounterArrayW(
        counter, format, &buffer_size, &item_count, nullptr);
    if (status != PDH_MORE_DATA && status != ERROR_SUCCESS) return false;
    if (buffer_size == 0 || item_count == 0) return true;
    if (buffer_size > static_cast<DWORD>(std::numeric_limits<int>::max())) return false;
    QByteArray buffer(static_cast<int>(buffer_size), 0);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    status = PdhGetFormattedCounterArrayW(counter, format, &buffer_size, &item_count,
                                          items);
    if (status != ERROR_SUCCESS) return false;
    out->reserve(static_cast<int>(item_count));
    for (DWORD i = 0; i < item_count; ++i) {
        const auto& item = items[i];
        if (item.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA &&
            item.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) {
            continue;
        }
        PdhItem reading;
        if (item.szName != nullptr) reading.name = QString::fromWCharArray(item.szName);
        reading.value = item.FmtValue.doubleValue;
        reading.status = item.FmtValue.CStatus;
        out->push_back(std::move(reading));
    }
    return true;
}

}  // namespace

std::optional<double> cpu_usage_percent(const CpuTimes& previous,
                                        const CpuTimes& current) {
    if (current.kernel + current.user <= previous.kernel + previous.user) {
        return std::nullopt;
    }
    const quint64 total_delta =
        (current.kernel + current.user) - (previous.kernel + previous.user);
    const quint64 idle_delta =
        current.idle >= previous.idle ? current.idle - previous.idle : 0;
    if (total_delta == 0) return std::nullopt;
    const double busy = static_cast<double>(total_delta > idle_delta
                                                ? total_delta - idle_delta
                                                : 0);
    return std::clamp(busy * 100.0 / static_cast<double>(total_delta), 0.0, 100.0);
}

std::optional<LuidParts> parse_gpu_luid_instance(const QString& instance) {
    const int luid_pos = instance.indexOf(QStringLiteral("luid_"), 0, Qt::CaseInsensitive);
    if (luid_pos < 0) return std::nullopt;
    const QString rest = instance.mid(luid_pos + 5);
    const int separator = rest.indexOf(QStringLiteral("_0x"));
    if (separator <= 0) return std::nullopt;
    const auto high = parse_hex32(rest.left(separator));
    QString low_text = rest.mid(separator + 1);
    const int end = low_text.indexOf(QLatin1Char('_'));
    if (end >= 0) low_text = low_text.left(end);
    const auto low = parse_hex32(low_text);
    if (!high.has_value() || !low.has_value()) return std::nullopt;
    return LuidParts{*high, *low};
}

std::optional<QString> parse_gpu_engine_type(const QString& instance) {
    const int pos = instance.indexOf(QStringLiteral("engtype_"), 0, Qt::CaseInsensitive);
    if (pos < 0) return std::nullopt;
    QString type = instance.mid(pos + 8);
    const int end = type.indexOf(QLatin1Char('_'));
    if (end >= 0) type = type.left(end);
    if (type.isEmpty()) return std::nullopt;
    return type;
}

quint64 luid_key(quint32 high, quint32 low) {
    return (static_cast<quint64>(high) << 32) | static_cast<quint64>(low);
}

double clamp_percent(double value) {
    if (!std::isfinite(value)) return 0.0;
    return std::clamp(value, 0.0, 100.0);
}

NetworkRate compute_network_rate(const QHash<quint64, NetworkCounters>& previous,
                                 const QHash<quint64, NetworkCounters>& current,
                                 qint64 elapsed_ms) {
    NetworkRate rate;
    if (elapsed_ms <= 0) return rate;
    quint64 in_delta = 0;
    quint64 out_delta = 0;
    bool matched = false;
    for (auto it = current.constBegin(); it != current.constEnd(); ++it) {
        const auto prev = previous.constFind(it.key());
        if (prev == previous.constEnd()) continue;
        matched = true;
        if (it.value().in_octets >= prev.value().in_octets) {
            in_delta += it.value().in_octets - prev.value().in_octets;
        }
        if (it.value().out_octets >= prev.value().out_octets) {
            out_delta += it.value().out_octets - prev.value().out_octets;
        }
    }
    if (!matched) return rate;
    const double seconds = static_cast<double>(elapsed_ms) / 1000.0;
    rate.valid = true;
    rate.rx_bps = static_cast<double>(in_delta) / seconds;
    rate.tx_bps = static_cast<double>(out_delta) / seconds;
    return rate;
}

double used_percent(quint64 used, quint64 total) {
    if (total == 0) return 0.0;
    return std::clamp(static_cast<double>(used) * 100.0 / static_cast<double>(total), 0.0,
                      100.0);
}

QString format_bytes(quint64 bytes) {
    const double value = static_cast<double>(bytes);
    if (value >= kTb) return QStringLiteral("%1 TB").arg(QString::number(value / kTb, 'f', 2));
    if (value >= kGb) return QStringLiteral("%1 GB").arg(QString::number(value / kGb, 'f', 1));
    if (value >= kMb) return QStringLiteral("%1 MB").arg(QString::number(value / kMb, 'f', 1));
    if (value >= kKb) return QStringLiteral("%1 KB").arg(QString::number(value / kKb, 'f', 1));
    return QStringLiteral("%1 B").arg(bytes);
}

QString format_rate(double bytes_per_second) {
    if (!std::isfinite(bytes_per_second) || bytes_per_second <= 0.0) {
        return QStringLiteral("0 B/s");
    }
    if (bytes_per_second >= kTb) {
        return QStringLiteral("%1 TB/s").arg(QString::number(bytes_per_second / kTb, 'f', 1));
    }
    if (bytes_per_second >= kGb) {
        return QStringLiteral("%1 GB/s").arg(QString::number(bytes_per_second / kGb, 'f', 1));
    }
    if (bytes_per_second >= kMb) {
        return QStringLiteral("%1 MB/s").arg(QString::number(bytes_per_second / kMb, 'f', 1));
    }
    if (bytes_per_second >= kKb) {
        return QStringLiteral("%1 KB/s").arg(QString::number(bytes_per_second / kKb, 'f', 1));
    }
    return QStringLiteral("%1 B/s").arg(QString::number(bytes_per_second, 'f', 0));
}

MetricHistory::MetricHistory(int capacity) : capacity_(std::max(1, capacity)) {}

void MetricHistory::push(double value) {
    if (values_.size() >= capacity_) values_.removeFirst();
    values_.push_back(std::isfinite(value) ? value : 0.0);
}

void MetricHistory::clear() { values_.clear(); }

QHash<quint64, double> sum_gpu_counter_by_luid(
    const QVector<GpuCounterReading>& readings) {
    QHash<quint64, double> sums;
    for (const auto& reading : readings) {
        sums[luid_key(reading.high, reading.low)] += reading.value;
    }
    return sums;
}

struct SystemMetricsProvider::Impl {
    int gpu_index = 0;

    CpuTimes cpu_previous;
    bool cpu_primed = false;
    bool suppress_cpu = false;

    QElapsedTimer network_clock;
    QHash<quint64, NetworkCounters> network_previous;
    bool network_primed = false;
    bool suppress_network = false;

    IDXGIFactory1* factory = nullptr;
    bool dxgi_tried = false;

    struct Adapter {
        QString name;
        QString vendor;
        quint32 high = 0;
        quint32 low = 0;
        quint64 dedicated = 0;
    };
    QVector<Adapter> adapters;

    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER utilization_counter = nullptr;
    PDH_HCOUNTER memory_counter = nullptr;
    bool pdh_tried = false;
    bool utilization_available = false;
    bool memory_available = false;
    QString gpu_error;

    ~Impl() {
        if (query != nullptr) PdhCloseQuery(query);
        if (factory != nullptr) factory->Release();
    }

    void init_dxgi() {
        if (dxgi_tried) return;
        dxgi_tried = true;
        IDXGIFactory1* created = nullptr;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&created))) || created == nullptr) {
            gpu_error = QStringLiteral("DXGI 初始化失败");
            return;
        }
        factory = created;
        for (UINT index = 0;; ++index) {
            IDXGIAdapter1* adapter = nullptr;
            if (factory->EnumAdapters1(index, &adapter) != S_OK || adapter == nullptr) {
                break;
            }
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) &&
                (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) {
                Adapter info;
                info.name = QString::fromWCharArray(desc.Description).trimmed();
                info.vendor = vendor_name(desc.VendorId);
                info.high = desc.AdapterLuid.HighPart;
                info.low = desc.AdapterLuid.LowPart;
                info.dedicated = static_cast<quint64>(desc.DedicatedVideoMemory);
                adapters.push_back(std::move(info));
            }
            adapter->Release();
        }
        if (adapters.isEmpty() && gpu_error.isEmpty()) {
            gpu_error = QStringLiteral("未检测到硬件显卡");
        }
    }

    void init_pdh() {
        if (pdh_tried) return;
        pdh_tried = true;
        if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) {
            gpu_error = QStringLiteral("GPU 性能计数器不可用");
            return;
        }
        utilization_available =
            PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0,
                                  &utilization_counter) == ERROR_SUCCESS;
        memory_available =
            PdhAddEnglishCounterW(query, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0,
                                  &memory_counter) == ERROR_SUCCESS;
        if (!utilization_available && !memory_available) {
            gpu_error = QStringLiteral("GPU 性能计数器不可用");
        } else if (!utilization_available && gpu_error.isEmpty()) {
            gpu_error = QStringLiteral("GPU 利用率不可用");
        }
    }

    GpuMetrics collect_gpu() {
        GpuMetrics out;
        init_dxgi();
        init_pdh();
        if (adapters.isEmpty()) {
            out.error = gpu_error.isEmpty() ? QStringLiteral("未检测到硬件显卡") : gpu_error;
            return out;
        }
        const int index = std::clamp(gpu_index, 0, static_cast<int>(adapters.size()) - 1);
        const Adapter& adapter = adapters.at(index);
        out.available = true;
        out.name = adapter.name;
        out.vendor = adapter.vendor;
        out.memory_total = adapter.dedicated;
        out.memory_total_known = adapter.dedicated > 0;
        out.error = gpu_error;

        if (query == nullptr || (utilization_counter == nullptr && memory_counter == nullptr)) {
            return out;
        }
        if (PdhCollectQueryData(query) != ERROR_SUCCESS) {
            if (out.error.isEmpty()) out.error = QStringLiteral("GPU 计数器读取失败");
            return out;
        }

        const quint64 selected_luid = luid_key(adapter.high, adapter.low);
        if (utilization_counter != nullptr) {
            QVector<PdhItem> items;
            if (read_pdh_array(utilization_counter, PDH_FMT_DOUBLE, &items)) {
                QHash<QString, double> engine_sums;
                for (const auto& item : items) {
                    const auto luid = parse_gpu_luid_instance(item.name);
                    if (!luid.has_value() ||
                        luid_key(luid->high, luid->low) != selected_luid) {
                        continue;
                    }
                    const QString engine = parse_gpu_engine_type(item.name)
                                               .value_or(QStringLiteral("GPU"));
                    engine_sums[engine] += item.value;
                }
                out.utilization_valid = true;
                double busiest = 0.0;
                for (const double value : engine_sums) busiest = std::max(busiest, value);
                out.utilization_percent = clamp_percent(busiest);
            } else if (out.error.isEmpty()) {
                out.error = QStringLiteral("GPU 利用率不可用");
            }
        }
        if (memory_counter != nullptr) {
            QVector<PdhItem> items;
            if (read_pdh_array(memory_counter, PDH_FMT_DOUBLE | PDH_FMT_NOSCALE, &items)) {
                QVector<GpuCounterReading> readings;
                readings.reserve(items.size());
                for (const auto& item : items) {
                    const auto luid = parse_gpu_luid_instance(item.name);
                    if (!luid.has_value()) continue;
                    readings.push_back(
                        GpuCounterReading{luid->high, luid->low, item.value});
                }
                const auto sums = sum_gpu_counter_by_luid(readings);
                const auto it = sums.constFind(selected_luid);
                out.memory_valid = true;
                out.memory_used = it == sums.constEnd()
                                      ? 0
                                      : static_cast<quint64>(std::max(0.0, it.value()));
            }
        }
        return out;
    }

    ResourceMetrics sample() {
        ResourceMetrics result;

        CpuTimes now;
        if (read_cpu_times(&now)) {
            if (!cpu_primed) {
                cpu_previous = now;
                cpu_primed = true;
            } else if (suppress_cpu) {
                suppress_cpu = false;
            } else {
                const auto percent = cpu_usage_percent(cpu_previous, now);
                if (percent.has_value()) {
                    result.cpu_valid = true;
                    result.cpu_percent = *percent;
                }
            }
            cpu_previous = now;
        }

        if (read_memory(&result.memory_used, &result.memory_total)) {
            result.memory_valid = true;
            result.memory_percent = used_percent(result.memory_used, result.memory_total);
        }

        result.gpu = collect_gpu();

        if (read_disk(&result.disk_used, &result.disk_total)) {
            result.disk_valid = true;
            result.disk_percent = used_percent(result.disk_used, result.disk_total);
        }

        QHash<quint64, NetworkCounters> current;
        if (read_network(&current)) {
            if (!network_primed) {
                network_previous = current;
                network_primed = true;
                network_clock.restart();
            } else if (suppress_network) {
                suppress_network = false;
                network_previous = current;
                network_clock.restart();
            } else {
                const qint64 elapsed = network_clock.restart();
                const NetworkRate rate =
                    compute_network_rate(network_previous, current, elapsed);
                result.network_valid = rate.valid;
                result.rx_bps = rate.rx_bps;
                result.tx_bps = rate.tx_bps;
                network_previous = current;
            }
        }
        return result;
    }
};

SystemMetricsProvider::SystemMetricsProvider(int gpu_index)
    : impl_(std::make_unique<Impl>()) {
    impl_->gpu_index = gpu_index;
}

SystemMetricsProvider::~SystemMetricsProvider() = default;

void SystemMetricsProvider::prime() {
    impl_->suppress_cpu = true;
    CpuTimes now;
    if (read_cpu_times(&now)) {
        impl_->cpu_previous = now;
        impl_->cpu_primed = true;
    }
    impl_->suppress_network = true;
    impl_->network_primed = true;
    impl_->network_previous.clear();
    QHash<quint64, NetworkCounters> current;
    if (read_network(&current)) impl_->network_previous = current;
    impl_->network_clock.restart();
}

ResourceMetrics SystemMetricsProvider::sample() { return impl_->sample(); }

}  // namespace fennec::negone