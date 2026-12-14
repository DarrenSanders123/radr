#include <unity.h>

#include "rail_graph_logic.h"

using rail_graph::Span;
using rail_graph::span;

namespace {

constexpr int kWidth = 100;  // one pixel per percent

void assertSpan(int start, int width, const Span &actual) {
    TEST_ASSERT_EQUAL_INT(start, actual.start);
    TEST_ASSERT_EQUAL_INT(width, actual.width);
}

// radr#103: with the Stroke Engine defaults (depth 10, stroke 50) the OSSM
// strokes from the start of the rail to 10 %, not between 5 and 10 %.
void test_default_stroke_engine_settings_start_at_the_rail_start() {
    assertSpan(0, 10, span(50.0f, 10.0f, kWidth));
}

// radr#103: at depth 50 and stroke 50 the OSSM still reaches the start of the
// rail, so the bar covers 0 to 50 %, not 25 to 50 %.
void test_stroke_is_not_a_share_of_depth() {
    assertSpan(0, 50, span(50.0f, 50.0f, kWidth));
    assertSpan(0, 30, span(80.0f, 30.0f, kWidth));
}

// Only once depth passes stroke does the stroke pull away from the start.
void test_stroke_pulls_away_once_depth_passes_stroke() {
    assertSpan(10, 50, span(50.0f, 60.0f, kWidth));
    assertSpan(50, 50, span(50.0f, 100.0f, kWidth));
    assertSpan(70, 20, span(20.0f, 90.0f, kWidth));
}

// Simple Penetration fixes depth at 100: the stroke is drawn back from the
// right edge, as before.
void test_simple_penetration_draws_back_from_the_right_edge() {
    assertSpan(75, 25, span(25.0f, 100.0f, kWidth));
    assertSpan(0, 100, span(100.0f, 100.0f, kWidth));
}

void test_span_keeps_one_pixel_inside_the_bar() {
    // No stroke: one pixel at the depth position, inside the inner area.
    assertSpan(99, 1, span(0.0f, 100.0f, kWidth));
    assertSpan(39, 1, span(0.0f, 40.0f, kWidth));
    // No depth: one pixel at the start of the rail.
    assertSpan(0, 1, span(50.0f, 0.0f, kWidth));
    assertSpan(0, 1, span(0.0f, 0.0f, kWidth));
}

void test_out_of_range_settings_are_clamped() {
    assertSpan(0, 100, span(150.0f, 120.0f, kWidth));
    assertSpan(0, 1, span(-10.0f, -5.0f, kWidth));
    assertSpan(99, 1, span(-10.0f, 100.0f, kWidth));
}

void test_span_scales_to_the_bar_width() {
    // The OSSM controls page draws a bar of DISPLAY_WIDTH - 20 = 300 pixels,
    // whose inner area is 294 pixels wide.
    assertSpan(0, 29, span(50.0f, 10.0f, 294));
    assertSpan(29, 147, span(50.0f, 60.0f, 294));
    assertSpan(0, 0, span(50.0f, 50.0f, 0));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_default_stroke_engine_settings_start_at_the_rail_start);
    RUN_TEST(test_stroke_is_not_a_share_of_depth);
    RUN_TEST(test_stroke_pulls_away_once_depth_passes_stroke);
    RUN_TEST(test_simple_penetration_draws_back_from_the_right_edge);
    RUN_TEST(test_span_keeps_one_pixel_inside_the_bar);
    RUN_TEST(test_out_of_range_settings_are_clamped);
    RUN_TEST(test_span_scales_to_the_bar_width);
    return UNITY_END();
}
