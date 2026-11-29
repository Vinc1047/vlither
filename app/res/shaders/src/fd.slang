import modules.common;

struct vs_input {
  [[vk::location(5)]] float rotation;
  [[vk::location(0)]] float2 pos;
  [[vk::location(1)]] float3 circ;
  [[vk::location(2)]] float4 color;
  [[vk::location(3)]] float flicker;
};

struct vs_output {
  float4 clipspace : SV_Position;
  [[vk::location(0)]] float2 uv;
  [[vk::location(1)]] float4 color;
  [[vk::location(3)]] float flicker;
};

[[vk::binding(0, 0)]] ConstantBuffer<Global> global;

vs_output vs_main(vs_input input) {
  vs_output output;

  float2 p = (input.pos - 0.5) * (input.circ.z * 2 + EDGE_SOFTNESS);
  float cs = cos(input.rotation), sn = sin(input.rotation);
  p = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
  float2 r = p + 0.5 * (input.circ.z + EDGE_SOFTNESS * 0.5);

  float2 hv = global.viewport * 0.5;
  float2 wp = r + input.circ.xy;
  float2 o = (wp - hv) / hv;

  output.clipspace = float4(o, 1);
  output.uv = input.pos;
  output.color = input.color;
  output.flicker = input.flicker;

  return output;
}

float4 food_fragment(vs_output input) {
  float d = length(input.uv * 2 - 1);
  float p = length(float2(ddx(d), ddy(d)));
  float f = lerp(0.45, 0.5, input.flicker);
  float a = smoothstep(0.0, EDGE_SOFTNESS, (f - d) / p) * 0.7;

  return (float4(input.color.rgb, input.color.a * a) + (f - d) * input.flicker);
}
// Classic Look (global.classic 2): vlither 1.6's food, a small bright core in a faint halo that fades out to the
// edge, at 1.6's sizes (redraw.c), flickering as the usual food does.
float4 classic_food(vs_output input) {
  float d = length(input.uv * 2 - 1);
  float p = max(length(float2(ddx(d), ddy(d))), 0.0001);
  float l = d * 2;
  float n = 1 - l;
  float core = smoothstep(0.0, 0.2, 1 - l * 4);
  float halo = smoothstep(0.0, EDGE_SOFTNESS, n * 0.5 / p) - core;
  // As in 1.6 the colour is scaled as well as the alpha, so the glow fades off fast under the additive blend. The
  // flicker whitens the core and brightens the glow.
  float a = saturate(core + halo * max(n, 0) * 0.65 * (1 + input.flicker));
  return float4(lerp(input.color.rgb, float3(1, 1, 1), 0.4 * input.flicker * core) * a, input.color.a * a);
}
// Apply after shape, texture and flicker so the complete food and neon intensity share one multiplier.
float4 fs_main(vs_output input) {
  float4 color = global.classic > 1.5 ? classic_food(input) : food_fragment(input);
  color.rgb *= global.food_brightness;
  return color;
}
