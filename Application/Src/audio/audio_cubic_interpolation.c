#include "audio/audio_cubic_interpolation.h"

float audio_cubic_interpolate(float before, float first, float second,
                              float after, float fraction) {
  const float squared = fraction * fraction;
  const float cubed = squared * fraction;
  const float first_tangent = (second - before) * 0.5f;
  const float second_tangent = (after - first) * 0.5f;
  return (2.0f * cubed - 3.0f * squared + 1.0f) * first +
         (cubed - 2.0f * squared + fraction) * first_tangent +
         (-2.0f * cubed + 3.0f * squared) * second +
         (cubed - squared) * second_tangent;
}
