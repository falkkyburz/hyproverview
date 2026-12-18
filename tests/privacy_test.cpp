#include "core/privacy.hpp"

#include <cassert>
#include <memory>

int main() {
    const auto first = std::make_shared<int>(1);
    const auto second = std::make_shared<int>(2);
    std::weak_ptr<int> owner = second;
    const Hypro::CMonitorScope local;
    assert(!local.includes(first, owner.lock()));
    assert(local.includes(second, owner.lock()));
    owner = first;
    assert(local.includes(first, owner.lock()));
    assert(!local.includes(second, owner.lock()));
    for (const auto setting : {"current", "", "invalid", "all monitors"})
        assert(!Hypro::CMonitorScope(setting).includes(first, second));

    const Hypro::CMonitorScope global(" ALL ");
    const Hypro::CMonitorScope separate(" Per-Monitor ");
    const Hypro::CMonitorScope mirrored(" All-Monitors ");
    assert(separate.perMonitor() && !global.perMonitor() && !local.perMonitor());
    assert(mirrored.perMonitor() && mirrored.combined());
    assert(separate.showsAllWorkspaces() && global.showsAllWorkspaces() &&
           mirrored.showsAllWorkspaces() && !local.showsAllWorkspaces());
    assert(separate.includes(first, first) && separate.includes(second, second));
    assert(!separate.includes(first, second) && !separate.includes(second, first));
    assert(!Hypro::CMonitorScope("per monitor").perMonitor());
    assert(global.includes(first, second));
    assert(mirrored.includes(first, second) && mirrored.includes(second, first));
    owner.reset();
    assert(!global.includes(first, owner.lock()));
    assert(!global.includes(owner.lock(), second));
    assert(!local.includes(owner.lock(), owner.lock()));

    std::string query(256, 'x');
    Hypro::discardQuery(query);
    assert(query.empty());
    query = "new";
    Hypro::discardQuery(query);
    Hypro::discardQuery(query);
    assert(query.empty());
}
