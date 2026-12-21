#include "doctest/doctest.h"

#include "fennec/host/connection/link_runner.h"

TEST_CASE("link runner: reconnect backoff matches the .NET table") {
    using fennec::host::LinkRunner;
    CHECK(LinkRunner::backoffDelayMs(1) == 1000);
    CHECK(LinkRunner::backoffDelayMs(2) == 2000);
    CHECK(LinkRunner::backoffDelayMs(3) == 4000);
    CHECK(LinkRunner::backoffDelayMs(4) == 8000);
    CHECK(LinkRunner::backoffDelayMs(5) == 15000);
    CHECK(LinkRunner::backoffDelayMs(6) == 30000);
    CHECK(LinkRunner::backoffDelayMs(60) == 30000);
}