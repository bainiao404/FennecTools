#include "doctest/doctest.h"

#include "fennec/platform/audio_endpoints.h"

namespace {

fennec::platform::AudioEndpointInfo endpoint(const QString& id, const QString& friendly,
                                         const QString& iface, bool virtual_device = false) {
    fennec::platform::AudioEndpointInfo info;
    info.id = id;
    info.friendly_name = friendly;
    info.interface_name = iface;
    info.suspected_virtual = virtual_device;
    return info;
}

}  // namespace

TEST_CASE("audio endpoints: swap input/output preserves names") {
    CHECK(fennec::platform::swapInputOutput(QStringLiteral("CABLE Input")) ==
          QStringLiteral("CABLE output"));
    CHECK(fennec::platform::swapInputOutput(QStringLiteral("CABLE In 16ch")) ==
          QStringLiteral("CABLE out 16ch"));
    CHECK(fennec::platform::swapInputOutput(QStringLiteral("Line 1")) == QStringLiteral("Line 1"));
}

TEST_CASE("audio endpoints: virtual render selection prefers an explicit id") {
    const QList<fennec::platform::AudioEndpointInfo> renders = {
        endpoint(QStringLiteral("a"), QStringLiteral("Speakers"), QStringLiteral("Realtek")),
        endpoint(QStringLiteral("b"), QStringLiteral("CABLE Input"), QStringLiteral("VB-Audio"),
                 true),
    };
    CHECK(fennec::platform::selectVirtualRenderEndpoint(renders, QStringLiteral("a")).id ==
          QStringLiteral("a"));
    CHECK(fennec::platform::selectVirtualRenderEndpoint(renders).id == QStringLiteral("b"));
    CHECK(fennec::platform::selectVirtualRenderEndpoint(renders, QStringLiteral("missing")).id ==
          QStringLiteral("b"));
}

TEST_CASE("audio endpoints: mic capture pairing follows the five-step policy") {
    const auto cable_in = endpoint(QStringLiteral("r1"), QStringLiteral("CABLE Input"),
                                   QStringLiteral("VB-Audio Virtual Cable"), true);
    const QList<fennec::platform::AudioEndpointInfo> captures = {
        endpoint(QStringLiteral("c1"), QStringLiteral("Microphone"), QStringLiteral("Realtek")),
        endpoint(QStringLiteral("c2"), QStringLiteral("CABLE Output"),
                 QStringLiteral("VB-Audio Virtual Cable"), true),
    };
    CHECK(fennec::platform::selectMicCaptureEndpoint(cable_in, captures).id ==
          QStringLiteral("c2"));

    const auto vac_line = endpoint(QStringLiteral("r2"), QStringLiteral("Line 1"),
                                   QStringLiteral("Virtual Audio Cable"), true);
    const QList<fennec::platform::AudioEndpointInfo> vac_captures = {
        endpoint(QStringLiteral("c3"), QStringLiteral("Line 1"),
                 QStringLiteral("Virtual Audio Cable"), true),
    };
    CHECK(fennec::platform::selectMicCaptureEndpoint(vac_line, vac_captures).id ==
          QStringLiteral("c3"));

    const auto voicemeeter = endpoint(QStringLiteral("r3"), QStringLiteral("VoiceMeeter Input"),
                                      QStringLiteral("VoiceMeeter"), true);
    const QList<fennec::platform::AudioEndpointInfo> voicemeeter_captures = {
        endpoint(QStringLiteral("c4"), QStringLiteral("VoiceMeeter Output"),
                 QStringLiteral("VoiceMeeter"), true),
    };
    CHECK(fennec::platform::selectMicCaptureEndpoint(voicemeeter, voicemeeter_captures).id ==
          QStringLiteral("c4"));

    CHECK(fennec::platform::selectMicCaptureEndpoint(cable_in, captures,
                                                 QStringLiteral("c1")).id == QStringLiteral("c1"));
    CHECK(fennec::platform::selectMicCaptureEndpoint(
              endpoint(QStringLiteral("r4"), QStringLiteral("HDMI"), QStringLiteral("NVIDIA")),
              captures)
              .id.isEmpty());
}