/**
 * @schema 2.28
 * @input direction: enum("horizontal", "vertical") = "horizontal"
 * @input step: number = 28
 * @input major: number = 6
 * @input color: color = #536166
 * @input thickness: number = 2
 * @input minor: number = 0.5
 */
const horiz = pencil.input.direction === "horizontal";
const len = horiz ? pencil.width : pencil.height;
const depth = horiz ? pencil.height : pencil.width;
const step = Math.max(2, pencil.input.step);
const major = Math.max(1, Math.round(pencil.input.major));
const t = pencil.input.thickness;
const nodes = [];
for (let i = 0; i * step <= len + 0.01; i++) {
  const pos = len - i * step;
  const l = i % major === 0 ? depth : depth * pencil.input.minor;
  nodes.push(horiz
    ? { type: "rectangle", name: "Kreska " + i, x: pos - t / 2, y: 0, width: t, height: l, fill: pencil.input.color }
    : { type: "rectangle", name: "Kreska " + i, x: 0, y: pos - t / 2, width: l, height: t, fill: pencil.input.color });
}
return nodes;
