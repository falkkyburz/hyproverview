#pragma once

#include "strings.hpp"
#include <string.h>

namespace Hypro {
    class CMonitorScope {
      public:
        explicit CMonitorScope(std::string_view setting = "current") :
            all(trimmedLower(setting) == "all") {}

        template <typename Monitor>
        bool includes(const Monitor& target, const Monitor& source) const {
            return target && source && (all || target == source);
        }

      private:
        bool all;
    };

    inline void discardQuery(std::string& query) {
        explicit_bzero(query.data(), query.size());
        query.clear();
    }
}
