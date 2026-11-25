#ifndef AUDIO_CUBIC_INTERPOLATION_H
#define AUDIO_CUBIC_INTERPOLATION_H

/* Catmull-Rom cubic Hermite interpolation between first and second.
 * before and after are the adjacent input samples. fraction is in [0, 1].
 * Fractions 0 and 1 return first and second exactly. */
float audio_cubic_interpolate(float before, float first, float second,
                              float after, float fraction);

#endif
