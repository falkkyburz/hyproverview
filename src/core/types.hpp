#pragma once

#include <algorithm>
#include <cmath>

namespace Hypro {
    struct SPoint {
        double x = 0.0;
        double y = 0.0;
    };

    struct SSize {
        double w = 1.0;
        double h = 1.0;
    };

    struct SBox {
        double x = 0.0;
        double y = 0.0;
        double w = 0.0;
        double h = 0.0;

        bool   contains(SPoint p) const {
            return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h;
        }

        SPoint middle() const {
            return {x + w / 2.0, y + h / 2.0};
        }

        SBox translated(double dx, double dy) const {
            return {x + dx, y + dy, w, h};
        }

        SBox scaledAroundCenter(double scale) const {
            const auto C  = middle();
            const auto NW = w * scale;
            const auto NH = h * scale;
            return {C.x - NW / 2.0, C.y - NH / 2.0, NW, NH};
        }
    };
}
