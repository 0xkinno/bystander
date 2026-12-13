# Bystander design

## Feeling
A printed magazine about road safety crossed with an emergency-desk instrument. Warm paper, night-dark
instrument panels, one ember accent per view. Calm and serious. Not a dashboard kit.

## Mark
A filled circle (the car's position) with one quarter arc leaving it (the call). The wordmark is set in
Big Shoulders Display 900, uppercase, tracked 0.02em.

## Colour
| Token | Value | Use |
|---|---|---|
| `--paper` | #F4EEE6 | page |
| `--paper-2` | #EADFCF | cards |
| `--ink` | #1B1611 | text |
| `--ink-2` | #5A4D40 | secondary text |
| `--ember` | #E0561B | the single accent: primary action, live dot |
| `--amber` | #F2A33A | signal glow and the call arc |
| `--rust` | #8C3A14 | headings accents, rules, small labels on paper |
| `--night` | #15110E | instrument panels |
| `--ok` | #4F7A52 | delivered |
| `--alarm` | #B8261B | refusal, loss |

Ember is used for fills behind ink or night text and for line art; small text on paper uses rust, which passes
WCAG AA on paper.

## Type
Big Shoulders Display 800/900 for display, uppercase. Instrument Serif italic for the hero subline and pull
quotes. Satoshi 400/500/700 for body and UI. JetBrains Mono for data. All self-hosted.
Scale: 14, 16, 18, 22, 28, 40, 64, 96, 128.

## Composition
- The page sits on paper with fibre grain (3 percent) and two soft glows: ember top right, amber bottom left.
- The hero is an editorial spread: headline column beside a night scene. Small instrument cards float over the
  scene, never over text.
- Ornament: hairline rules, numbered tracked labels, mono coordinates as captions, crop marks on imagery.
- Cards glow under the pointer (ember, 14 percent); off for touch and reduced motion.

## Motion
One signature: the call arc draws from the car to the desk in 1.4 s, then one amber ring at the desk.
Elsewhere only a single reveal per section and number tickers. `prefers-reduced-motion` shows final states.

## Honesty in the interface
Every replay says what produced it. A browser run of the C core is labelled as such; it is never presented as a
QNX recording.
