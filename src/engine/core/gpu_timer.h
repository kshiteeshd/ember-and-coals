#pragma once
// GPU timing with OpenGL timer queries (EW_PROF=1): how long a stretch of draw calls really takes
// on the GPU, independent of frame caps, vsync or battery throttling. Results lag a few frames
// (queries are read back without stalling) and are averaged.
#include <cstdint>

namespace ew::gpu {

/** Times the GL commands between begin(slot) and end(slot). Slots 0..7. No-op unless enabled(). */
bool enabled();
void begin(int slot);
void end(int slot);
/** Average GPU milliseconds of a slot over its recent frames. */
float ms(int slot);

} // namespace ew::gpu
