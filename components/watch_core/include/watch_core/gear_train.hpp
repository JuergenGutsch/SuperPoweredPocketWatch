#pragma once

// Angles for meshing gears (decorative gear train in the watch face).
// Angles are in degrees, clockwise positive (screen coordinates).

namespace watch_core {

// Wraps any angle into [0, 360).
float normalize_degrees(float degrees);

// Angle of a gear driven by `driver`: meshing gears turn in opposite
// directions, at the ratio of their tooth counts, plus a fixed phase that
// lines teeth up with gaps.
float driven_gear_angle(float driver_degrees, int driver_teeth, int driven_teeth, float phase_degrees);

// Driver gear angle after `elapsed_seconds`, turning `degrees_per_second`,
// advancing in discrete beats like an escapement (beats_per_second >= 1).
float ticking_angle(double elapsed_seconds, float degrees_per_second, int beats_per_second);

}  // namespace watch_core
