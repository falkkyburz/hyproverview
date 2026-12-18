#pragma once

#include "strings.hpp"
#include <string.h>

namespace Hypro {
    class CMonitorScope {
      public:
        explicit CMonitorScope(std::string_view setting = "current") {
            const auto mode = trimmedLower(setting);
            all             = mode == "all" || mode == "all-monitors";
            separate        = mode == "per-monitor" || mode == "all-monitors";
        }

        bool perMonitor() const {
            return separate;
        }

        bool combined() const {
            return all;
        }

        bool showsAllWorkspaces() const {
            return all || separate;
        }

        template <typename Monitor>
        bool includes(const Monitor& target, const Monitor& source) const {
            return target && source && (all || target == source);
        }

      private:
        bool all;
        bool separate;
    };

    inline void discardQuery(std::string& query) {
        explicit_bzero(query.data(), query.size());
        query.clear();
    }
}
