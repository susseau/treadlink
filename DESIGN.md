# Look of the tablet page

Rules for plans and code of the page at `/tablet`
(`components/web_server/web/tablet/`). The styles there are the source of
truth: a change of a value listed here changes this file in the same commit.
Sizes are in pixels of the design, 1024 × 640; `js/fit-to-window.js` shrinks
the whole page to a smaller window.

## Design file

The screens are drawn in `docs/prototypes/ekran-treningu.pen`. Open it in
Pencil (pen.dev) or read it through its MCP server; it is not readable as text.
The `context` fields of its elements describe their behavior.

## Colors

Values stand only in `theme.css`, each with a light and a dark one. Use them as
`var(--name)`; `tools/tablet_colors.test.mjs` rejects a color written anywhere
else.

- `bg`: page background, text on filled buttons and run blocks, outline of the
  chart dot
- `surface`: background of the header switches and the cancel button
- `line`: border of the header switches and of a disabled button
- `ink`: main text and numbers, the kilometer marks, the default filled button,
  the mark of the present moment in the plan strip
- `muted`: units and the icons next to them, secondary text, past phases, the
  time ruler, the thin chart line, missing or disabled values
- `target`: target band of the current phase, future phases in the strip,
  phases other than runs on the plan screen
- `targetSoft`: target bands of the previous and the next phase
- `targetInk`: target numbers, the current phase in the strip, runs on the plan
  screen, the start button
- `live`: what is measured now: the big number, its chart line, average and
  dot, the done part of the current phase; also "Zakończ" while it asks for the
  second tap
- `warn`: problems: a lost connection in the header, a message about the plan

## Type

`Barlow` is for words and units, `Barlow Condensed` for numbers. Exceptions in
`Barlow`: the minutes in the plan strip and numbers inside sentences. The
device serves only the weights 500 and 600 of Barlow and 600 of Barlow
Condensed, so use no others. Numbers that change in place have
`font-variant-numeric: tabular-nums`.

| Barlow Condensed | Size | Weight |
| ---------------- | ---- | ------ |
| Big numbers of the workout | 160, time left from 100 minutes on: 104 | 600 |
| Corner numbers | 104 | 600 |
| Length of the plan | 68 | 600 |
| Numbers in the strip over the chart | 38 | 600 |
| Length of the next phase in the chart | 32 | 600 |
| Ranges and lengths on the plan screen | 28 | 600 |
| Clock, target range of the next phase | 26 | 600 |
| Target range and average of the current phase | 24 | 600 |
| Time ruler | 18 | 500 in the styles, drawn with the 600 font |

| Barlow | Size | Weight |
| ------ | ---- | ------ |
| Title of a message screen | 64 | 600 |
| Name of the plan | 56 | 600 |
| Instruction to start the belt | 40 | 600 |
| Large buttons | 30 | 600 |
| Header title, problem with the plan | 26 | 600 |
| Detail of a message screen | 26 | 500 |
| Header indicators, phase names | 22 | 600 |
| Units, source of the plan, explanations | 22 | 500 |
| Minutes in the plan strip | 20 | 500, current phase 600 |

## Spacing and shapes

- Side margins 32, so the content is 960 wide. The header takes the top 56.
- No rounded corners; buttons need `border-radius: 0`, because Safari rounds
  them. Only the chart dot, line ends and icons are round.
- Between phase blocks 4. Between an icon and its text: 8 in the header and the
  corners, 10 in the strip over the chart, 14 in the large buttons.
- In the header 24 between groups, 22 between indicators, 12 between the
  switches and the clock.
- A place to touch is at least 48 high. Large buttons are 96 high: one is 600
  wide, two side by side are 294 each with 12 between them.
- Borders: 1 on the header switches; 2 on the cancel button, a disabled button
  and the frame of the current kilometer.
- Icons come from Lucide, except the treadmill, and take the color of their
  text. Their sizes: 24 in the header switches, the corners and the swap sign,
  26 in the strip over the chart, 28 (box) in the header indicators, 32 in the
  large buttons. The heart and the footprints keep their own size, 24 and 26,
  wherever they are.

## Plan strip and phase chart

- Phase block in the strip: 14 high, a run 30; `muted` past, `targetInk`
  current with `live` for its done part, `target` future
- Mark of the present moment in the strip: 4 × 40; `ink`
- Line of the main measure: 5 thick; `live`
- Line of the other measure: 2 thick; `muted`
- Line of the average: 2 thick; `live`
- Dot of the present moment: 26 across with its 4 outline; `live`, outline `bg`
- Ticks of the time ruler: 2 × 6, long ones 2 × 12; `muted`

The main measure is the one shown as the big number: the heart rate, or the
pace after a touch. The ends and joins of both measured lines are round.
