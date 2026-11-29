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
  [[vk::location(4)]] nointerpolation float shape;
};

[[vk::binding(0, 0)]] ConstantBuffer<Global> global;
[[vk::binding(4, 0)]] Sampler2D food_shape;

static const float GLOW = 2.4;

vs_output vs_main(vs_input input) {
  vs_output output;

  // The quad is GLOW times the usual one, about the same centre: the room the glow needs around the food.
  float2 p = (input.pos - 0.5) * (input.circ.z * 2 + EDGE_SOFTNESS) * GLOW;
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
  output.shape = input.shape;

  return output;
}

// Read only this shape's atlas tile: glow must never pick up an adjacent drawing.
float3 custom_light(float2 uv, float tile, float3 food_color) {
  if (any(uv < 0) || any(uv > 1)) return float3(0, 0, 0);
  uv = clamp(uv, float2(0.5 / 128.0), float2(1.0 - 0.5 / 128.0));
  if (tile >= 0) uv = (uv + float2((int)tile % 8, (int)tile / 8)) / 8.0;
  float4 ink = food_shape.Sample(uv);
  return ink.rgb + food_color * ink.a;
}

float4 food_fragment(vs_output input) {
  float pulse = lerp(0.8, 1.25, input.flicker);
  if (global.food_shader > 4.5) {
    // A soft Gaussian halo of the actual drawing, including its holes and fixed colours.
    float2 uv = (input.uv - 0.5) * GLOW + 0.5;
    float3 light = float3(0, 0, 0);
    const float weights[5] = {1, 4, 6, 4, 1};
    [unroll] for (int y = -2; y <= 2; y++) {
      [unroll] for (int x = -2; x <= 2; x++) {
        light += custom_light(uv + float2(x, y) * 0.075, input.shape, input.color.rgb)
                 * (weights[x + 2] * weights[y + 2] / 256.0);
      }
    }
    return float4(light * pulse, input.color.a * 0.9);
  }
  float2 q = (input.uv * 2 - 1) * GLOW;
  float rim = lerp(0.45, 0.5, input.flicker);
  float distance;
  if (global.food_shader > 3.5) {
    float d = max(abs(q.x), abs(q.y));
    float inner = lerp(0.33, 0.36, input.flicker);
    distance = abs(d - (rim + inner) * 0.5) - (rim - inner) * 0.5;
  } else if (global.food_shader > 2.5) {
    float2 uv = q * 0.5 + 0.5;
    distance = -min((0.5 * (1 - uv.y) - abs(uv.x - 0.5)) / 1.118034, uv.y) * 2;
  } else if (global.food_shader > 1.5) {
    distance = max(abs(q.x), abs(q.y)) - rim;
  } else if (global.food_shader > 0.5) {
    float inner = lerp(0.35, 0.4, input.flicker);
    float outer = lerp(0.46, 0.55, input.flicker);
    distance = abs(length(q) - (outer + inner) * 0.5) - (outer - inner) * 0.5;
  } else {
    // Preserve the existing halo for the ordinary round food.
    float reach = saturate(1 - length(q) / GLOW);
    return float4(input.color.rgb, input.color.a * saturate(reach * reach * reach * pulse * 1.1));
  }
  float glow = exp(-max(0, distance) * 7.0) * pulse;
  return float4(input.color.rgb, input.color.a * saturate(glow));
}

// Apply after shape, texture and flicker so the complete food and neon intensity share one multiplier.
float4 fs_main(vs_output input) {
  float4 color = food_fragment(input);
  color.rgb *= global.food_brightness;
  return color;
}
