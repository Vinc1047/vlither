module common;

public static const float EDGE_SOFTNESS = 2;
public static const float PI = 3.14159265359;

public struct Global {
  public float2 viewport;
  public float2 bg_size;
  public float3 bg_color;
  public float3 bd_color;
  public float4 minimap_circ;
  public float2 view;
  public float2 lview;
  public float zoom;
  public float bg_opacity;
  public float bg_scale;
  public float bd_opacity;
  public float bd_radius; 
  public float grd;
  public float max_minimap_size;
  public float minimap_data_size;
  public float minimap_opacity;
  public float minimap_player_hidden;
  public float bg_screen;
  public float star_density;
  public float star_twinkle;
  public float star_flares;
  public float star_size;
  public float star_time;
  public float star_x;
  public float star_y;
  public float bg_span;
  public float bg_shift_x;
  public float bg_shift_y;
  public float bg_ratio;
  public float star_scale;
  public float food_brightness;
  public float food_shader;
  public float4 map_center_color;
  public float map_center_radius;
  // Classic Look (vlither 1.6's snakes, food and minimap): 1 when on.
  public float classic;
}

// Classic Look, as vlither 1.6 drew a snake's body: a plain colour shaded like a tube, lighter along its middle
// and darker to its sides, and slightly darker towards the tail end of each part. uv is the part's quad (x along the
// snake). 1.6's edge was a fixed share of the quad, jagged when zoomed out and blurred when zoomed in: here it is a
// pixel wide at every zoom, as on the other snakes.
public float4 classic_body(float2 uv, float4 color) {
  float d = length(2 * uv - 1);
  float p = max(length(float2(ddx(d), ddy(d))), 0.0001);
  float a = smoothstep(0.0, EDGE_SOFTNESS, (1 - d) / p);
  float v = pow(saturate(1 - abs(uv.y - 0.5) / 0.5), 0.35);
  v = lerp(v, 1 - d * 0.5, 0.375);
  v *= 1.22 - 0.44 * uv.x / 7;
  return float4(saturate(color.rgb * v), color.a * a);
}

// Smooth Skin: a body part drawn as a capsule reaching to the next part towards the head, so the parts join into
// one tube with straight sides instead of a row of circles. Its uv rectangle is {stretch, shade, -1, 4}: the quad is
// (1 + stretch) times as long as it is wide, the capsule's straight middle being stretch radii long on each side.
public float smooth_stretch(float4 rect) { return rect.z < 0 && rect.w > 3.5 ? max(rect.x, 0) : 0; }
public bool smooth_part(float4 rect) { return rect.z < 0 && rect.w > 3.5; }
// Shaded by the distance across the snake only, so it is the same all along and the round end a part lays over
// the one before it leaves no ring: plain in the middle, a little darker at the sides. shade 0 (Solid, Flat and
// their outline) keeps the colour flat.
public float4 smooth_body(float2 uv, float stretch, float shade, float4 color) {
  float2 q = float2((2 * uv.x - 1) * (1 + stretch), 2 * uv.y - 1);
  float d = length(float2(max(abs(q.x) - stretch, 0), q.y));
  float p = max(length(float2(ddx(d), ddy(d))), 0.0001);
  float a = smoothstep(0.0, EDGE_SOFTNESS, (1 - d) / p);
  float v = 1 + shade * (0.04 - 0.30 * pow(saturate(abs(q.y)), 3));
  return float4(saturate(color.rgb * v), color.a * a);
}

// And its shadow: black, strongest in the middle and fading out to the edge.
public float4 classic_shadow(float2 uv, float4 color) {
  float d = length(2 * uv - 1);
  float p = max(length(float2(ddx(d), ddy(d))), 0.0001);
  float a = smoothstep(0.0, EDGE_SOFTNESS, (1 - d) / p);
  float f = saturate(1 - d);
  return float4(0, 0, 0, color.a * a * saturate(f + f * f * f));
}
