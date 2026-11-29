import modules.common;

struct vs_input {
  [[vk::location(0)]] float2 pos;
  [[vk::location(1)]] float4 circ;
  [[vk::location(2)]] float4 uv;
  [[vk::location(3)]] float4 color;
};

struct vs_output {
  float4 clipspace : SV_Position;
  [[vk::location(0)]] float2 uv;
  [[vk::location(1)]] float2 uv2;
  [[vk::location(2)]] float4 color;
  // The instance's uv rectangle as it came. A negative width marks what is drawn by rule and not from the
  // atlas, and the height says what: 0 a mouth (x is how far it is open, 0 to 1, and y its shape), 1 a bar
  // (an eyebrow, a bone, a leg: x is how far it arches, -1 to 1, and y half its thickness), 2 a Classic Look body
  // part and 3 its shadow, 4 a Smooth Skin part (common.slang).
  [[vk::location(3)]] float4 rect;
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

  output.clipspace = float4(o, 1);
  output.uv = input.pos;
  output.uv2 = input.uv.xy + input.pos * input.uv.zw;
  output.color = input.color;
  output.rect = input.uv;

  return output;
}

// A mouth, in the quad's own space (-1 to 1, x towards where the snake is heading): flat
// on the side of the eyes and round towards the snout, with the tongue at its front. Closed, it is a thin
// curved line. The shapes after the first have teeth in it, white over the tongue: 1 a row of square teeth
// with one missing, 2 two rows of pointed teeth that close on each other, 3 a pair of fangs.
float4 mouth(float2 q, float open, float shape, float4 color) {
  const float back = -0.5, half_width = 0.8, reach = 1.05;
  float depth = half_width * reach * lerp(0.16, 1.0, open);
  float2 e = float2((q.x - back) / depth, q.y / half_width);
  float d = length(e);
  float p = max(length(float2(ddx(d), ddy(d))), 0.001);
  float inside = smoothstep(0.0, EDGE_SOFTNESS, (1 - d) / p);
  float px = max(abs(ddx(q.x)) + abs(ddy(q.x)), 0.001);
  inside *= smoothstep(0.0, EDGE_SOFTNESS, (q.x - back) / px);
  // The tongue rises from the front as the mouth opens.
  float t = length((q - float2(back + depth * 1.05, 0)) / float2(depth * 0.62, half_width * 0.6));
  float tp = max(length(float2(ddx(t), ddy(t))), 0.001);
  float tongue = smoothstep(0.0, EDGE_SOFTNESS, (1 - t) / tp) * smoothstep(0.15, 0.6, open);
  float3 c = lerp(color.rgb, float3(0.96, 0.42, 0.52), tongue);
  // Across the mouth from the flat side (0) to the front (1), and from one corner to the other (-1 to 1).
  float u = (q.x - back) / depth, v = q.y / half_width;
  float pu = max(abs(ddx(u)) + abs(ddy(u)), 0.001), pv = max(abs(ddx(v)) + abs(ddy(v)), 0.001);
  float teeth = 0;
  if (shape > 2.5) {
    // Fangs: two long points hanging from the flat side.
    float w = max(1 - abs(abs(v) - 0.42) / 0.2, 0);
    teeth = saturate((0.66 * w - u) / pu);
  } else if (shape > 1.5) {
    // Razor teeth: points from the flat side, and between them points from the front.
    float upper = 1 - abs(2 * frac((v + 0.9) / 0.36) - 1);
    float lower = 1 - abs(2 * frac((v + 0.9) / 0.36 + 0.5) - 1);
    teeth = max(saturate((0.46 * upper - u) / pu), saturate((d - (1 - 0.42 * lower)) / p) * step(0.25, u));
  } else if (shape > 0.5) {
    // Four square teeth along the flat side, the second of them gone.
    float slot = (v + 0.62) / 0.31, place = frac(slot);
    float present = step(0, slot) * step(slot, 4) * (floor(slot) == 1 ? 0 : 1);
    teeth = present * saturate(min(place - 0.07, 0.93 - place) * 0.31 / pv) * saturate((0.34 - u) / pu);
  }
  c = lerp(c, float3(0.97, 0.97, 0.92), teeth);
  return float4(c, inside * color.a);
}

// A bar with round ends along the quad's x, bent into an arch: an eyebrow, and bent by nothing a bone or a
// leg. radius is half its thickness, the quad's half being 1; it reaches 0.9 of the way to the quad's sides.
float4 bar(float2 q, float arch, float radius, float4 color) {
  radius = radius > 0.001 ? min(radius, 0.85) : 0.2;
  q.y += arch * 0.38 * (q.x * q.x - 0.4);
  float d = length(float2(max(abs(q.x) - (0.9 - radius), 0), q.y));
  float p = max(length(float2(ddx(d), ddy(d))), 0.001);
  return float4(color.rgb, color.a * smoothstep(0.0, EDGE_SOFTNESS, (radius - d) / p));
}

float4 fs_main(vs_output input) {
  if (smooth_part(input.rect)) return smooth_body(input.uv, input.rect.x, input.rect.y, input.color);
  if (input.rect.z < 0 && input.rect.w > 2.5) return classic_shadow(input.uv, input.color);
  if (input.rect.z < 0 && input.rect.w > 1.5) return classic_body(input.uv, input.color);
  if (input.rect.z < 0 && input.rect.w > 0.5) return bar(2 * input.uv - 1, input.rect.x, input.rect.y, input.color);
  if (input.rect.z < 0) return mouth(2 * input.uv - 1, input.rect.x, input.rect.y, input.color);
  float4 c = tex_atlas.Sample(input.uv2).rgba;
  float d = length(2 * input.uv - 1);
  float p = length(float2(ddx(d), ddy(d)));
  float a = smoothstep(0.0, EDGE_SOFTNESS, (1 - d) / p);
  return input.color * float4(c.rgb, a * c.a);
}