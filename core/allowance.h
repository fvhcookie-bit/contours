#pragma once

#include "output.h"

namespace contour {

// Rear lathe, +Z right and +X up. X is a physical radius coordinate.
std::optional<Point> toolTipFromCenter(Point center, double noseRadius, int orientation);

enum class AllowanceMode { Axes = 0, Normal = 1, StockLeft = 2, StockRight = 3 };

struct Allowance {
    AllowanceMode mode = AllowanceMode::Axes;
    double x = 0;  // Radial shift (Axes), signed left normal distance (Normal), or radial stock.
    double z = 0;  // Axial shift (Axes), zero (Normal), or axial stock.
};

struct AllowanceChoice {
    std::size_t boundary = 0;
    std::vector<Point> points;
};

// Boundaries are numbered from zero (first endpoint); choices are indices into
// the previously offered points. A missing entry or -1 requests alternatives.
bool offsetProfile(const std::vector<ProfilePart> &input, const std::vector<Allowance> &bySource,
                   std::vector<ProfilePart> &output, std::size_t &failedSource,
                   const std::vector<int> &choices, AllowanceChoice &pending);

// One setting per original block, including any transitions owned by it.
// An empty table requests the original profile. On failure no partial path is
// returned and failedSource identifies the original block.
bool offsetProfile(const std::vector<ProfilePart> &input, const std::vector<Allowance> &bySource,
                   std::vector<ProfilePart> &output, std::size_t &failedSource);

}  // namespace contour
