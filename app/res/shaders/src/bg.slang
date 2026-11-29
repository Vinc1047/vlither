import modules.common;

struct vs_input {
  [[vk::location(0)]] float2 pos;
};

struct vs_output {
  float4 clipspace : SV_Position;
  [[vk::location(0)]] float2 uv;
};

[[vk::binding(0, 0)]] ConstantBuffer<Global> global;
[[vk::binding(2, 0)]] Sampler2D bg_tex;

vs_output vs_main(vs_input input) {
  vs_output output;
  output.clipspace = float4(input.pos * 2 - 1, 0.0, 1.0);
  output.uv = input.pos;
  return output;
}

float star_hash(float2 p, float seed) {
  return frac(sin(dot(p, float2(127.1, 311.7)) + seed * 74.7) * 43758.5453);
}

// The Galaxy's stars, by the screen's pixels: one to a cell at most, kept clear of its edges so that only its own cell
// has to be looked at. They go by the camera and the zoom as the C side says.
float3 galaxy_stars(float2 sx, float3 color) {
  float2 p = (sx - global.viewport * 0.5) * global.star_scale + float2(global.star_x, global.star_y);
  float t = global.star_time;
  float2 cell = floor(p / 56.0);
  if (star_hash(cell, 1.0) < global.star_density) {
    float2 at = (0.25 + 0.5 * float2(star_hash(cell, 2.0), star_hash(cell, 3.0))) * 56.0;
    float big = star_hash(cell, 4.0);
    float pulse = 0.5 + 0.5 * sin(t * (0.5 + 2.2 * star_hash(cell, 5.0)) + star_hash(cell, 6.0) * 6.2831853);
    float bright = (0.25 + 0.75 * big) * (1.0 - global.star_twinkle + global.star_twinkle * pulse);
    float d = length(p - cell * 56.0 - at) / ((0.6 + 1.5 * big * big) * 2.4);
    color = lerp(color, float3(0.85, 0.92, 1.0), saturate(1.0 - d) * bright);
  }
  // The bright ones swell up into a cross of light and fade, each time somewhere else.
  float2 wide = floor(p / 420.0);
  float period = 7.0 + 9.0 * star_hash(wide, 7.0), at_time = t / period + star_hash(wide, 8.0), round_no = floor(at_time);
  float phase = (at_time - round_no) / 0.55;
  if (phase < 1.0 && star_hash(wide + round_no, 9.0) < global.star_flares * 0.6) {
    float swell = sin(phase * 3.1415927);
    float reach = 34.0 * global.star_size * swell * swell + 0.001;
    float2 d = p - wide * 420.0 - (0.25 + 0.5 * float2(star_hash(wide + round_no, 10.0), star_hash(wide + round_no, 11.0))) * 420.0;
    float2 side = abs(d);
    float thick = max(0.7, 0.035 * reach);
    float ray = max(saturate(1.0 - side.y / thick) * saturate(1.0 - side.x / reach), saturate(1.0 - side.x / thick) * saturate(1.0 - side.y / reach));
    float glow = saturate(1.0 - length(d) / (reach * 0.55)) * 0.55;
    float3 tint = lerp(float3(0.45, 0.95, 0.85), float3(0.7, 0.45, 1.0), star_hash(wide + round_no, 12.0));
    color = lerp(color, tint, saturate(max(ray, glow)) * swell);
    color = lerp(color, float3(1.0, 1.0, 1.0), saturate(1.0 - length(d) / (reach * 0.13 + 1.5)) * swell);
  }
  return color;
}

// Composite straight alpha so the ring also works with the background hidden.
float4 map_center_ring(float4 background,float2 sx){
  if(global.map_center_color.a<=0.0)return background;
  float2 center=global.viewport*0.5+(global.grd-global.view)*global.zoom;
  float distance=length(sx-center);
  float radius=global.map_center_radius*global.zoom;
  float coverage=1.0-smoothstep(0.75,2.25,abs(distance-radius));
  float alpha=global.map_center_color.a*coverage;
  float opacity=alpha+background.a*(1.0-alpha);
  float3 color=(global.map_center_color.rgb*alpha+background.rgb*background.a*(1.0-alpha))/max(opacity,0.00001);
  return float4(color,opacity);
}

float4 fs_main(vs_output input) {
  float2 sx = input.uv * global.viewport;
  if(global.bg_opacity<=0.0)return map_center_ring(float4(0,0,0,0),sx);
  if (global.bg_screen > 0.5) {
    // Between the texels' middles: the sampler repeats, and would blend in the far edge.
    // The texture is larger than the screen and made a few times a second: between those it is slid and scaled along with the camera.
    float2 tex_uv = 0.5 + ((input.uv - 0.5) * global.bg_ratio + float2(global.bg_shift_x, global.bg_shift_y) / global.viewport) / global.bg_span;
    float3 screen = bg_tex.Sample((tex_uv * (global.bg_size - 1.0) + 0.5) / global.bg_size).rgb;
    if (global.star_density > 0.0 || global.star_flares > 0.0) screen = galaxy_stars(sx, screen);
    return map_center_ring(float4(screen, 1.0),sx);
  }
  float2 c = global.viewport * 0.5;
  float2 wp = (sx - c) / (global.zoom) + global.view;
  float2 uv = wp / (global.bg_size * global.bg_scale);
  float4 bg_col = bg_tex.Sample(uv);
  return map_center_ring(float4(bg_col.rgb * global.bg_color, global.bg_opacity),sx);
}