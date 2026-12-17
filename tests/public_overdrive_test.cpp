#include "daisy_track_drive.h"
#include <cassert>
#include <cmath>
#include <cstring>

int main() {
  // Compare with the original two calls, including changes either side of
  // the coefficient refresh threshold and bypass between driven samples.
  groove::DaisyTrackDrive stereo, reference;
  const float amounts[] = {0, .25f, .2509f, .2511f, 1, .9995f, 0, .002f, .001f};
  for (unsigned i = 0; i < 1024; ++i) {
    float l = (int(i % 71) - 35) * .1f, r = (int(i % 31) - 15) * .08f;
    for (float amount : amounts) {
      float expected_l = reference.process(l, amount);
      float expected_r = reference.process(r, amount);
      stereo.process_stereo(l, r, amount);
      assert(!std::memcmp(&l, &expected_l, sizeof l));
      assert(!std::memcmp(&r, &expected_r, sizeof r));
    }
  }
  groove::DaisyTrackDrive drive;
  assert(drive.process(0.37f, 0) == 0.37f);
  float low = drive.process(0.3f, 0.25f);
  float high = drive.process(0.3f, 1.0f);
  assert(std::isfinite(low) && std::isfinite(high));
  assert(std::fabs(low - 0.3f) > 0.001f);
  assert(std::fabs(high - low) > 0.001f);
  for (int i = -20; i <= 20; ++i) {
    float y = drive.process(float(i) * 0.1f, 1.0f);
    assert(std::isfinite(y) && std::fabs(y) <= 1.01f);
  }
}
