#include "doctest/doctest.h"

#include <QHash>
#include <QVector>
#include <QThread>

#include <cmath>

#include "system_metrics.h"

using namespace fennec::negone;

TEST_CASE("system metrics: cpu usage deltas") {
    CpuTimes previous{100, 200, 100};
    CpuTimes current{150, 250, 150};
    const auto percent = cpu_usage_percent(previous, current);
    REQUIRE(percent.has_value());
    CHECK(*percent == doctest::Approx(50.0));

    CpuTimes same = previous;
    CHECK_FALSE(cpu_usage_percent(previous, same).has_value());

    CpuTimes idle_heavy{250, 250, 150};  // idle delta 150, total delta 100
    const auto clamped = cpu_usage_percent(previous, idle_heavy);
    REQUIRE(clamped.has_value());
    CHECK(*clamped == doctest::Approx(0.0));
}

TEST_CASE("system metrics: gpu luid parsing and aggregation") {
    const auto luid = parse_gpu_luid_instance(
        QStringLiteral("pid_1234_luid_0x00000000_0x0000ABCD_phys_0_eng_0_engtype_3D"));
    REQUIRE(luid.has_value());
    CHECK(luid->high == 0);
    CHECK(luid->low == 0xABCDu);
    CHECK(luid_key(luid->high, luid->low) == 0xABCDull);

    const auto second = parse_gpu_luid_instance(
        QStringLiteral("luid_0x00000001_0x23456789_phys_0"));
    REQUIRE(second.has_value());
    CHECK(second->high == 1);
    CHECK(second->low == 0x23456789u);

    CHECK_FALSE(parse_gpu_luid_instance(QStringLiteral("pid_1_eng_0")).has_value());
    CHECK_FALSE(parse_gpu_luid_instance(QStringLiteral("luid_bad_value")).has_value());

    CHECK(*parse_gpu_engine_type(
              QStringLiteral("luid_0x0_0x1_phys_0_eng_0_engtype_3D")) ==
          QStringLiteral("3D"));
    CHECK(*parse_gpu_engine_type(
              QStringLiteral("luid_0x0_0x1_phys_0_eng_1_engtype_Copy")) ==
          QStringLiteral("Copy"));
    CHECK_FALSE(parse_gpu_engine_type(QStringLiteral("luid_0x0_0x1_phys_0"))
                    .has_value());

    const QVector<GpuCounterReading> readings{
        {0, 0xABCD, 30.0}, {0, 0xABCD, 20.0}, {1, 0x23456789, 7.5}};
    const auto sums = sum_gpu_counter_by_luid(readings);
    CHECK(sums.value(0xABCDull) == doctest::Approx(50.0));
    CHECK(sums.value((1ull << 32) | 0x23456789ull) == doctest::Approx(7.5));
}

TEST_CASE("system metrics: network rate deltas") {
    QHash<quint64, NetworkCounters> previous;
    previous.insert(1, NetworkCounters{1000, 500});
    QHash<quint64, NetworkCounters> current;
    current.insert(1, NetworkCounters{2000, 1500});

    const auto rate = compute_network_rate(previous, current, 1000);
    CHECK(rate.valid);
    CHECK(rate.rx_bps == doctest::Approx(1000.0));
    CHECK(rate.tx_bps == doctest::Approx(1000.0));

    current.insert(2, NetworkCounters{9999, 9999});  // new interface has no delta
    const auto with_new = compute_network_rate(previous, current, 1000);
    CHECK(with_new.valid);
    CHECK(with_new.rx_bps == doctest::Approx(1000.0));

    QHash<quint64, NetworkCounters> only_new;
    only_new.insert(2, NetworkCounters{9999, 9999});
    CHECK_FALSE(compute_network_rate(previous, only_new, 1000).valid);
    CHECK_FALSE(compute_network_rate(previous, current, 0).valid);

    QHash<quint64, NetworkCounters> wrapped;
    wrapped.insert(1, NetworkCounters{500, 400});
    const auto wrap_rate = compute_network_rate(previous, wrapped, 1000);
    CHECK(wrap_rate.valid);
    CHECK(wrap_rate.rx_bps == doctest::Approx(0.0));
}

TEST_CASE("system metrics: percentages and formatting") {
    CHECK(used_percent(50, 100) == doctest::Approx(50.0));
    CHECK(used_percent(200, 100) == doctest::Approx(100.0));
    CHECK(used_percent(1, 0) == doctest::Approx(0.0));
    CHECK(clamp_percent(-3.0) == doctest::Approx(0.0));
    CHECK(clamp_percent(130.0) == doctest::Approx(100.0));
    CHECK(clamp_percent(std::nan("")) == doctest::Approx(0.0));

    CHECK(format_bytes(512) == QStringLiteral("512 B"));
    CHECK(format_bytes(1024) == QStringLiteral("1.0 KB"));
    CHECK(format_bytes(1024 * 1024) == QStringLiteral("1.0 MB"));
    CHECK(format_rate(0.0) == QStringLiteral("0 B/s"));
    CHECK(format_rate(1024.0) == QStringLiteral("1.0 KB/s"));
    CHECK(format_rate(-1.0) == QStringLiteral("0 B/s"));
}

TEST_CASE("system metrics: metric history keeps the newest samples") {
    MetricHistory history(3);
    history.push(1.0);
    history.push(2.0);
    history.push(3.0);
    history.push(4.0);
    REQUIRE(history.values().size() == 3);
    CHECK(history.values().at(0) == doctest::Approx(2.0));
    CHECK(history.values().at(1) == doctest::Approx(3.0));
    CHECK(history.values().at(2) == doctest::Approx(4.0));
    history.clear();
    CHECK(history.values().isEmpty());
}

TEST_CASE("system metrics: optional live provider smoke") {
    if (qEnvironmentVariableIsEmpty("FENNEC_METRICS_LIVE")) return;
    SystemMetricsProvider provider(0);
    provider.prime();
    provider.sample();
    QThread::msleep(1200);
    const ResourceMetrics metrics = provider.sample();
    MESSAGE("cpu=" << metrics.cpu_valid << "/" << metrics.cpu_percent
                    << " mem=" << metrics.memory_valid << "/" << metrics.memory_percent
                    << " gpu=" << metrics.gpu.available << "/"
                    << metrics.gpu.utilization_valid << "/"
                    << metrics.gpu.utilization_percent << " name="
                    << metrics.gpu.name.toStdString()
                    << " vram=" << metrics.gpu.memory_valid << "/"
                    << metrics.gpu.memory_used << "/" << metrics.gpu.memory_total
                    << " disk=" << metrics.disk_valid << "/" << metrics.disk_percent
                    << " net=" << metrics.network_valid << "/" << metrics.rx_bps << "/"
                    << metrics.tx_bps);
    CHECK(metrics.cpu_valid);
    CHECK(metrics.memory_valid);
    CHECK(metrics.disk_valid);
    CHECK(metrics.cpu_percent >= 0.0);
    CHECK(metrics.cpu_percent <= 100.0);
}
