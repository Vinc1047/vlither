import modules.common;

// Body parts of see-through snakes. Depth-tested so a snake covers each pixel
// once: |depth| is the snake's layer, negative marks the soft-rim pass.
struct vs_input {
  [[vk::location(0)]] float2 pos;
  [[vk::location(1)]] float4 circ;
  [[vk::location(2)]] float4 uv;
  [[vk::location(3)]] float4 color;
  [[vk::location(4)]] float depth;
};

struct vs_output {
  float4 clipspace : SV_Position;
  [[vk::location(0)]] float2 uv;
  [[vk::location(1)]] float2 uv2;
  [[vk::location(2)]] float4 color;
  [[vk::location(3)]] float rim;
  // Negative: a Classic Look body part, shaded by rule instead of from the atlas (bp.slang's rect).
  [[vk::location(4)]] float classic;
  // A Smooth Skin part's stretch (common.slang), negative for any other part.
  [[vk::location(5)]] float smooth;
  [[vk::location(6)]] float shade;
};

[[vk::binding(0, 0)]] ConstantBuffer<Global> global;
[[vk::binding(1, 0)]] Sampler2D tex_atlas;

vs_output vs_main(vs_input input) {
  vs_output output;

  float2 p = (input.pos - 0.5) * (input.circ.z + EDGE_SOFTNESS);
  p.x *= 1 + smooth_stretch(input.uv);

  float s = sin(input.circ.w);
  float c = cos(input.circ.w);

  float2 r = float2(p.x * c - p.y * s, p.x * s + p.y * c) + 0.5 * (input.circ.z + EDGE_SOFTNESS * 0.5);

  float2 hv = global.viewport * 0.5;
  float2 wp = r + input.circ.xy;
  float2 o = (wp - hv) / hv;

  output.clipspace = float4(o.x, o.y, abs(input.depth), 1);
  output.uv = input.pos;
  output.uv2 = input.uv.xy + input.pos * input.uv.zw;
  output.color = input.color;
  output.rim = input.depth < 0 ? 1 : 0;
  output.classic = input.uv.z < 0 && input.uv.w > 1.5 && input.uv.w < 3.5 ? -1 : 1;
  output.smooth = smooth_part(input.uv) ? smooth_stretch(input.uv) : -1;
  output.shade = input.uv.y;

  return output;
}

float4 fs_main(vs_output input) {
  if (input.classic < 0 || input.smooth >= 0) {
    float4 k = input.smooth >= 0 ? smooth_body(input.uv, input.smooth, input.shade, input.color) : classic_body(input.uv, input.color);
    if (input.rim > 0.5) {
      if (k.a < 1.0 / 255.0) discard;
      return k;
    }
    if (k.a < 0.99 * input.color.a) discard;
    return float4(k.rgb, input.color.a);
  }
  float4 c = tex_atlas.Sample(input.uv2).rgba;
  float d = length(2 * input.uv - 1);
  float p = length(float2(ddx(d), ddy(d)));
  float a = smoothstep(0.0, EDGE_SOFTNESS, (1 - d) / p) * c.a;
  if (input.rim > 0.5) {
    if (a < 1.0 / 255.0) discard;
    return input.color * float4(c.rgb, a);
  }
  if (a < 0.99) discard;
  return input.color * float4(c.rgb, 1);
}
