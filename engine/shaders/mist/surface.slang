// For surface shaders, which decide how models and sprites look. Such a shader is a file
// shaders/<name>.surface.slang in a game, with this function:
//
//     import mist.surface;
//     float3 shade(Surface s) { return s.color * s.light(); }
module mist_surface;
__exported import mist.frame;

// The sunlight that reaches a surface with a real direction, from 0 to 1.
float sun_on_surface(float3 p, float3 n)
{
    float facing = dot(n, frame.to_sun.xyz);
    if (facing <= 0)
        return 0;
    // Stepping off the surface keeps it from shadowing itself. The more it
    // slants away from the sun, the further that has to be.
    float slant = sqrt(saturate(1 - facing * facing));
    float3 clear = p + n * frame.to_sun.w * (2.5 * slant + 0.5);
    return facing * sun_visibility(clear);
}

// The same for a standing sprite: a flat card that stands for something round, so the
// way the card faces must not show.
// - The sun lights it as it lights level ground, so that it fits its surroundings
//   and does not change as the camera turns.
// - Its shadow is cast by a card turned to the sun instead of the camera
//   (caster_card in light_math.cpp), which gives a full silhouette from any side.
// - `axis` is the point at this height on the line the two cards turn about. Only
//   there is a shadow looked up, a little toward the sun and off the ground: in
//   front of its own card, so it never shadows itself, while shadows of other
//   things climb it from the feet.
float sun_on_standing(float3 axis)
{
    float3 clear = axis + (frame.sun_side.xyz + float3(0, 1, 0)) * 3 * frame.to_sun.w;
    return saturate(frame.to_sun.y) * sun_visibility(clear);
}

public enum Kind
{
    Unlit,    // a sprite that keeps its own colours
    Solid,    // a model, or a sprite that lies or stands as it looks: ground, walls
    Standing, // a sprite that turns to the camera
};

// One point of what is being drawn.
public struct Surface
{
    public float3 color;    // of the texture and the tint, linear
    public float3 position; // in the world
    public float3 normal;   // toward the side that is seen, length 1
    public float2 uv;       // in the texture
    public float2 pixel;    // on the screen, from the top left
    public Kind kind;
    public float3 axis;     // of a standing sprite: the point at this height on the line it turns about

    // Direct sunlight, from 0 to 1. It has hard steps only where shadows begin.
    public float sun()
    {
        switch (kind)
        {
        case Kind::Unlit: return 1;
        case Kind::Standing: return sun_on_standing(axis);
        default: return sun_on_surface(position, normal);
        }
    }

    // The light of the point lights.
    public float3 lamps()
    {
        float3 sum = 0;
        if (kind == Kind::Unlit)
            return sum;
        for (int i = 0; i < int(frame.ambient.w); ++i)
        {
            float3 to_light = frame.lights[i].position_radius.xyz - position;
            float facing = kind == Kind::Standing ? 1 : saturate(dot(normal, normalize(to_light)));
            sum += light_falloff(frame.lights[i], to_light) * facing;
        }
        return sum;
    }

    // The light in the shade.
    public float3 ambient()
    {
        if (kind == Kind::Solid)
            return frame.ambient.rgb * lerp(0.7, 1, normal.y * 0.5 + 0.5); // less from below, to show the shape
        return kind == Kind::Unlit ? 1 : frame.ambient.rgb;
    }

    // All light, as the engine's own look has it. Multiply it with `color`.
    public float3 light()
    {
        if (kind == Kind::Unlit)
            return 1;
        return ambient() + frame.sun_color.rgb * sun() + lamps();
    }
};
