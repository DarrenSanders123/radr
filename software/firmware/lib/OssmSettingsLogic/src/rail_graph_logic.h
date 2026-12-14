#pragma once

// Where the OSSM's stroke sits on its rail, as LinearRailGraph draws it. No
// hardware dependencies, so it is tested natively.
namespace rail_graph {

/// The filled part of the bar, in pixels from the left of its inner area.
struct Span {
    int start;
    int width;
};

inline float clampPercent(float value) {
    if (value < 0.0f) return 0.0f;
    if (value > 100.0f) return 100.0f;
    return value;
}

/// The part of the rail the OSSM moves over for a stroke and a depth, both 0 to
/// 100 % of the rail.
///
/// The OSSM's Stroke Engine turns depth and stroke into lengths of the measured
/// rail independently (OSSM stroke_engine.cpp: depth% and stroke% of
/// measuredStrokeMm) and strokes between depth - stroke and depth, held at the
/// start of the rail (StrokeEngine pattern.h and its constrain to minStep).
/// Stroke is not a share of depth: while stroke is at least depth the stroke
/// starts at 0, and only a deeper depth moves it away. Simple Penetration
/// fixes depth at 100, which draws the stroke back from the right edge.
///
/// The span is at least one pixel wide and stays inside [0, innerWidth].
inline Span span(float strokePercent, float depthPercent, int innerWidth) {
    if (innerWidth < 1) return {0, 0};
    const float depth = clampPercent(depthPercent);
    const float stroke = clampPercent(strokePercent);
    const float startPercent = depth > stroke ? depth - stroke : 0.0f;

    int end = int(innerWidth * depth / 100.0f);
    int start = int(innerWidth * startPercent / 100.0f);
    if (end - start < 1) {
        if (end >= 1) {
            start = end - 1;
        } else {
            end = start + 1;
        }
    }
    return {start, end - start};
}

}  // namespace rail_graph
