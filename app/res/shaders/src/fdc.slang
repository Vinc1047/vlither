import modules.common;

struct vs_input {
  [[vk::location(5)]] float rotation;
  [[vk::location(0)]] float2 pos;
  [[vk::location(1)]] float3 circ;
  [[vk::location(2)]] float4 color;
  [[vk::location(3)]] float flicker;
  [[vk::location(4)]] float shape;
};

struct vs_output {
  float4 clipspace : SV_Position;
  [[vk::location(0)]] float2 uv;
  [[vk::location(1)]] float4 color;
  [[vk::location(3)]] float flicker;
};

[[vk::binding(0, 0)]] ConstantBuffer<Global> global;
[[vk::binding(4, 0)]] Sampler2D food_shape;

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
  int tile = max(0, (int)input.shape);
  output.uv = input.shape < 0 ? input.pos : (input.pos + float2(tile % 8, tile / 8)) / 8.0;
  output.color = input.color;
  output.flicker = input.flicker;

  return output;
}

// The player's own drawing: the light of its fixed colours (red, green, blue) and, by its alpha, the
// food's own colour, added up.
float4 food_fragment(vs_output input) {
  float4 shape = food_shape.Sample(input.uv);
  float3 own = lerp(input.color.rgb, float3(1, 1, 1), input.flicker * 0.4);
  float3 light = shape.rgb * lerp(1.0, 1.25, input.flicker) + own * shape.a;
  return float4(light, input.color.a * 0.85);
}

// Apply after shape, texture and flicker so the complete food and neon intensity share one multiplier.
float4 fs_main(vs_output input) {
  float4 color = food_fragment(input);
  color.rgb *= global.food_brightness;
  return color;
}
