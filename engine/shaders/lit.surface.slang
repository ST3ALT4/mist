// The engine's own look.
import mist.surface;

float3 shade(Surface s) { return s.color * s.light(); }
