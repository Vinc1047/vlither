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
  float2 p = input.uv;
  float half_width = 0.5 * (1.0 - p.y);
  float edge = half_width - abs(p.x - 0.5);
  float bottom = p.y;
  float d = min(edge, bottom);
  float aa = max(fwidth(d), 0.001);
  float a = smoothstep(-EDGE_SOFTNESS * aa, EDGE_SOFTNESS * aa, d) * 0.7;
  return float4(lerp(input.color.rgb, float3(1, 1, 1), input.flicker * 0.5),
                input.color.a * a);
}

// Apply after shape, texture and flicker so the complete food and neon intensity share one multiplier.
float4 fs_main(vs_output input) {
  float4 color = food_fragment(input);
  color.rgb *= global.food_brightness;
  return color;
}
