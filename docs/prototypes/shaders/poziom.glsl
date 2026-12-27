/** @resolution */
uniform vec2 u_resolution;

/**
 * @label Poziom (0 = dolny limit, 1 = gorny limit)
 * @default 0.5
 * @range -0.5, 1.5
 */
uniform float u_level;

/**
 * @label Gorny limit, px od gory
 * @default 0
 */
uniform float u_top;

/**
 * @label Dolny limit, px od gory
 * @default 100
 */
uniform float u_bottom;

/**
 * @label Wypelnienie
 * @color
 * @default #CF3F1B
 */
uniform vec3 u_fill;

/**
 * @label Kreskowanie
 * @color
 * @default #CF3F1B
 */
uniform vec3 u_hatch;

/**
 * @label Odstep kresek
 * @default 8
 * @range 3, 24
 */
uniform float u_spacing;

/**
 * @label Grubosc kreski
 * @default 2
 * @range 0.5, 8
 */
uniform float u_line;

/** @sdf */
uniform sampler2D u_sdf;

/**
 * @label Obrys pustej czesci
 * @default 0
 * @range 0, 8
 */
uniform float u_outline;

void main() {
  vec2 p = gl_FragCoord.xy;
  float fromTop = u_resolution.y - p.y;
  float levelY = mix(u_bottom, u_top, u_level);
  if (fromTop >= levelY) {
    gl_FragColor = vec4(u_fill, 1.0);
    return;
  }
  float d = mod((p.x + p.y) * 0.70710678, u_spacing);
  float a = 1.0 - smoothstep(u_line * 0.5 - 0.5, u_line * 0.5 + 0.5, abs(d - u_spacing * 0.5));
  if (u_outline > 0.0) {
    float dist = texture2D(u_sdf, p / u_resolution).r;
    a = max(a, 1.0 - smoothstep(u_outline - 0.5, u_outline + 0.5, dist));
  }
  gl_FragColor = vec4(u_hatch * a, a);
}
